# Security Checks

This document describes **what the helper actually inspects** before it trusts a package,
and **how each signal feeds into the trust percentage**. Nothing here is a hard pass/fail
on its own — every check is a weighted signal, and almost every weight is configurable.
The golden rule throughout: **signals must be judged in context, not in isolation.**

> **Recursive by design:** If a package depends on other AUR packages, *every* check below
> runs against those dependencies too — recursively, all the way down. A package is only as
> trustworthy as the weakest link in its dependency tree. The trust score of a parent is
> influenced (weight configurable) by the trust scores of its AUR dependencies.

* * *

## 0. The Sandboxed, Network-Isolated Build

Before any signal is even scored, the build itself is contained. **Every package is built
inside a sandbox that has no network access by default** — the build runs in its own network
namespace, completely cut off from the outside world. Sources are fetched and verified *up
front*, then the namespace goes dark and the actual build happens offline.

This isn't just defense-in-depth for its own sake — it kills an entire class of supply-chain
tricks outright. A PKGBUILD that looks clean but quietly `curl`s a second-stage payload during
`build()` simply **fails loudly** instead of succeeding silently, because the network it's
reaching for isn't there. The attack surface of "what the build does while you're not looking"
collapses to almost nothing.

-   **No-network builds by default** — The single strongest structural defense the helper has.
    A build that needs the network to succeed has to *say so*.
-   **Per-package network whitelisting** — Some builds genuinely need to pull deps at build
    time (Go modules, Rust crates, npm). For those, network access is whitelisted **per
    package**, explicitly, and the fact that a package *needs* network during build is itself
    a (low-weight) signal worth surfacing. (`FUNC-001`, `INSTALL-003`)
-   **Artifacts-only handoff** — The host never sees the build environment. Only the finished,
    inspected artifacts are copied over.

> Like every network-touching feature in the helper, the per-package whitelist is opt-in and
> configurable. The default posture is: **no network, no exceptions, until you grant one.**

* * *

## 1. Source Analysis

**Look at the sources and where they actually point.** The question is always: *do these
sources make sense for what this package claims to be?*

-   **Trustworthiness of the origin** — A source pointing at a well-known Git forge
    (GitHub, GitLab, Codeberg, sourcehut) is a reasonable starting point, but **not an
    instant pass**. A repo can still be malicious, abandoned, or freshly created to look
    legitimate. Treat "it's on GitHub" as one weak positive signal, not a verdict.
-   **Source domain sanity** — Raw IP addresses (`SRC-003`, `URL-001`), URL shorteners
    (`SRC-004`, `URL-002`), dynamic-DNS domains (`URL-003`), obfuscated IPs (`SRC-009`),
    and insecure transports like plain HTTP/FTP (`SRC-001`) are all suspicious and weighted
    accordingly.
-   **Host consistency** — Does the source host match the upstream `url`? (`SRC-008`)
    A package claiming to be "Firefox" but pulling binaries from an unrelated host is a
    strong negative signal. Same goes for VCS sources hosted somewhere unexpected (`SRC-006`).
-   **Pinning** — Is a VCS source pinned to a specific commit, or does it float on a moving
    branch? (`SRC-007`) Unpinned sources mean the code you reviewed today might not be the
    code that builds tomorrow.

### Patch inspection

If the PKGBUILD applies **patches**, scan them. The patch should do what you'd reasonably
expect — adjust build flags, fix a compile error, tweak a path. What it should **not** do is
quietly drop random files into the system, modify unrelated binaries, or pull in extra code.
A patch *can* legitimately install files, but that's exactly the kind of thing that needs a
second look rather than a free pass.

* * *

## 2. Community & Reputation Signals

These are the "soft" signals. They matter, but they're the easiest to misread, so they carry
**lower default weight** and **always need context**.

-   **Active comments** — An AUR page with active, recent comments is a small plus.
    Silence is *neutral*, not negative: plenty of large, mature AUR packages sit untouched
    for long stretches because they simply work. **Don't punish maturity.**
-   **Comment content** — Scan the actual text. If users are reporting "this is malware,"
    "stole my SSH keys," "do not install," that's a heavy negative signal — far more
    meaningful than comment *count*.
-   **Package age** — How old is the package? A genuinely well-known project shouldn't be
    two days old. Very young packages get a warning by default (**threshold configurable**),
    but age must be read in context: a brand-new package from a known, reputable maintainer
    is very different from a brand-new package from an account created last week.

* * *

## 3. Maintainer Research

**Who is behind this package?** A maintainer with a track record of other well-known,
long-lived packages is a positive signal. A maintainer with no history, a freshly created
account, or a name suspiciously close to a trusted maintainer (impersonation) is a negative
one. This research is automatable to a degree and feeds into the score — but, like everything
here, it's weighted, not decisive.

* * *

## 4. Upstream Health

Look at the upstream URL. If it's a GitHub / GitLab / Codeberg-style forge, inspect the
repository itself:

-   **Commit history** — Plenty of commits over time suggests a real, living project.
    A single commit from two days ago on a repo claiming to be an established tool is **sus**.
-   **Activity shape** — Steady history vs. a sudden burst-then-silence vs. completely dead.
    The *shape* of activity tells you more than any single number.
-   **Stars / forks / issues** — Useful corroboration, but gameable, so weight them lightly.

* * *

## 5. PKGBUILD & Build-Script Inspection

This is the heart of the static analysis. Inspect the **PKGBUILD itself, its history, and
every file it calls.**

-   **PKGBUILD history** — Has the package recently *gained* risky behavior it didn't have
    before? (`PROV-001`) A package that was clean for years and suddenly added a `curl | sh`
    in the last revision deserves real scrutiny.
-   **Called files** — Don't stop at the PKGBUILD. Inspect everything it invokes:
    `.install` hooks, `.INSTALL` scripts, helper scripts, systemd units, etc. Malicious
    payloads love to hide one layer down from the file everyone actually reads.
-   **Build log** — Inspect the log produced during the sandboxed build. Behavior that only
    shows up at build time (network calls, file writes outside the build dir) is caught here
    even when it's obfuscated in the source.
-   **Destructive / suspicious actions** — Removal of the home directory, writes to system
    auth files, PATH/`LD_PRELOAD` manipulation, and the like are flagged hard.
-   **Language** If its a git repo does the language that is used to compile (go , gcc and so on) in the package build make sense with what was
    provided in the git repo. if this project is writen in c but it uses mmostly go compile that is sus, not an instant redflag but weard!

### What the scanner is looking for

The static analysis runs against the **117 built-in detection codes** below, grouped by
severity. Each match contributes to the trust percentage according to its severity weight
(all weights configurable). A single `CRITICAL` hit can be enough to push a package into the
"warn and ask the user" path on its own.

* * *

## 6. Binary-Artifact Analysis (`-bin` packages)

A huge slice of the AUR is just **repackaged precompiled binaries** — the `-bin` family.
These are a blind spot for everything in section 5, because there's no meaningful source to
read: the PKGBUILD is a thin wrapper around a download, and the *actual* code is an opaque
blob. Treating a `-bin` package the same as a from-source package would be a real gap.

So `-bin` packages get **special handling**:

-   **Flagged as opaque** — The helper marks a package as binary-shipping and notes, plainly,
    that source-level static analysis can't see inside it. That fact alone nudges the score
    and is surfaced to the user — not as a condemnation, but as honesty about what *can't* be
    verified.
-   **Surface-level binary inspection** — `strings`, entropy analysis, and section/header
    sanity on the shipped binaries. High-entropy regions where you'd expect normal code,
    or strings that look like exfiltration endpoints, are signals worth raising.
-   **Threat-intel lookup (opt-in)** — The artifact's hash can be checked against VirusTotal
    (`TI-VT-001`) and its source URL against URLhaus (`TI-URLHAUS-001`). Off by default,
    network-gated, fully configurable — but for `-bin` packages it's often the *only* window
    into what the blob actually is.

> The honest framing matters here: for a `-bin` package the helper is candid that it's scoring
> the *wrapper and reputation*, not the code. The user deserves to know the difference.

* * *

## 7. Reproducible-Build Verification

For packages that support it, **a deterministic build should produce a deterministic output.**
The helper can build a package and compare the result against a second build — or against a
known-good hash from another source — to confirm the artifact is reproducible.

The signal isn't "non-reproducible = malicious" — plenty of legitimate builds embed
timestamps or paths and aren't bit-for-bit stable. The signal is **mismatch where there
shouldn't be one**: a package that's *supposed* to be reproducible (or was last time) and
suddenly isn't is a subtle but real red flag, the kind that catches a tampered build server
or an injected artifact that source review would never see. Like everything else, it's a
weighted contribution, opt-in for the cost it adds, and read in context.

* * *

## 8. Online Escalation for Critical Hits

**When a package triggers a `CRITICAL` finding, escalate to live research.** The helper can
scrape relevant pages — Reddit, the Arch forums, the AUR comments, issue trackers — to see
what people have said about this package *recently*. A fresh wave of "this is malware" reports
should weigh far more heavily than a clean static scan from six months ago. This keeps the
helper responsive to threats that emerge *after* a package was last reviewed.

> Like the optional AI review, anything that reaches out to the network is **opt-in and
> configurable** — users who want a fully offline tool can disable it.

* * *

## How signals combine into the trust percentage

No single check is the verdict. Each signal above produces a weighted contribution, and the
helper rolls them all up into **one trust percentage** that the user actually sees. The intent
is *nuance over binary* — a package isn't simply "blocked," it's "72% — flagged for an
unpinned VCS source and a two-day-old maintainer account, but otherwise clean."

-   **Severity-weighted findings** — Each detection code contributes according to its
    severity (CRITICAL ≫ HIGH > MEDIUM > LOW). All weights configurable.
-   **Context modifiers** — Reputation, age, upstream health, and maintainer history nudge
    the score up or down rather than acting as gates.
-   **Recursive rollup** — Dependency trust scores feed (weighted) into the parent's score.
-   **Thresholds** — Configurable cut-offs decide what auto-allows, what warns, and what
    blocks. When in doubt, **warn and ask the user** — never silently abort, never silently
    install.

### Diff-review on updates

**An update is not a fresh install, and the helper doesn't treat it like one.** When you
update a package, you've already reviewed and trusted some *previous* version of it — so the
only thing that actually matters is **what changed since then.** Re-presenting the whole
package as if it were brand new buries the one thing you need to see.

Instead, the helper shows a **clean diff of the PKGBUILD and every called file** between the
version you last installed and the new one, with:

-   **New detection hits highlighted inline** — A finding that was already there last time is
    context; a finding that's *new in this revision* is the headline. This is `PROV-001`
    (package gained risky behavior) turned into a first-class workflow.
-   **The score delta, front and center** — "This package was **94%** last time, it's **71%**
    now — here's exactly what changed." A drop in score on update is one of the loudest signals
    there is, because it means a package you already trusted just started doing something it
    didn't do before. if its not save this time dont update!

-   **Unchanged = fast path** — If the diff is empty or trivial (a version bump and a checksum,
    nothing else), the helper can say so plainly and get out of your way. The scrutiny scales
    with the change.

### Trust decay

**A score isn't valid forever.** A package needs to be rescaned every update!


## Custom & Community Rules

The built-in catalog is the floor, not the ceiling. Users and the community can extend it
with their own **TOML rule definitions**, which load alongside the built-ins (`EXAMPLE-001`
is the shipped sample to copy from). Custom rules get their own IDs, severities, and weights,
tuneable using lua!

* * *

## Detection Rules Reference

Some detections i though of!

### CRITICAL severity

| Code | Name | Category | Detector | CWE |
|------|------|----------|----------|-----|
| `ATOMIC-001` | Atomic Arch malicious npm/bun package | Malicious Code | rules | CWE-506 |
| `ATOMIC-002` | Node/Bun package manager in install hook | Malicious Code | rules | CWE-494 |
| `ATOMIC-003` | eBPF rootkit / payload artifact | Persistence | rules | CWE-506 |
| `BROWSER-001` | Browser profile access | Credential Theft | rules | CWE-522 |
| `BROWSER-002` | Browser database access | Credential Theft | rules | CWE-522 |
| `CRED-001` | SSH key access | Credential Theft | rules | CWE-522 |
| `CRED-002` | GPG key access | Credential Theft | rules | CWE-522 |
| `CRED-003` | Password file access | Credential Theft | rules | CWE-522 |
| `CRED-005` | Keyring / wallet access | Credential Theft | rules | CWE-522 |
| `CRYPTO-001` | Mining pool connection | Cryptomining | rules | CWE-506 |
| `CRYPTO-002` | Cryptominer binary | Cryptomining | rules | CWE-506 |
| `CRYPTO-003` | Monero/Bitcoin wallet address | Cryptomining | rules | CWE-506 |
| `DEEP-001` | Decode-and-execute flow | Obfuscation | deep | CWE-506 |
| `DLE-001` | Curl pipe to shell | Command Injection | rules | CWE-94 |
| `DLE-002` | Wget pipe to shell | Command Injection | rules | CWE-94 |
| `DLE-003` | Curl output executed | Command Injection | rules | CWE-94 |
| `ENV-001` | LD_PRELOAD manipulation | Malicious Code | rules | CWE-426 |
| `ENV-003` | Bashrc/profile modification | Persistence | rules | CWE-506 |
| `EXEC-002` | Shell -c command substitution fetch | Malicious Code | rules | CWE-494 |
| `EXEC-REMOTE` | Fetches and runs external code | Malicious Code | remote_exec | CWE-494 |
| `EXFIL-001` | Curl POST data exfiltration | Data Exfiltration | rules | CWE-200 |
| `EXFIL-002` | Netcat data transfer | Data Exfiltration | rules | CWE-200 |
| `EXFIL-003` | Discord/Telegram webhook | Data Exfiltration | rules | CWE-506 |
| `EXFIL-004` | DNS exfiltration | Data Exfiltration | rules | CWE-200 |
| `EXFIL-008` | Slack/Teams webhook exfiltration | Data Exfiltration | rules | CWE-200 |
| `INSTALL-001` | Python execution in install script | Malicious Code | rules | CWE-94 |
| `INSTALL-003` | Network access in install script | Network Security | rules | CWE-494 |
| `INSTALL-004` | Language package manager invoked in install hook | Malicious Code | rules | CWE-494 |
| `IOC-001` | Known indicator-of-compromise match | Malicious Code | ioc | CWE-506 |
| `PASTE-001` | Pastebin download | Malicious Code | rules | CWE-506 |
| `PERSIST-001` | Systemd service creation in install | Persistence | rules | CWE-506 |
| `PERSIST-002` | Systemd timer creation | Persistence | rules | CWE-506 |
| `PERSIST-004` | rc.local modification | Persistence | rules | CWE-506 |
| `PERSIST-006` | Systemd masquerading | Persistence | rules | CWE-506 |
| `PRIV-001` | Sudo usage in a build function | Privilege Escalation | privilege | CWE-250 |
| `PRIV-002` | SUID/SGID bit set in a function | Privilege Escalation | privilege | CWE-732 |
| `PRIV-003` | Sudoers modification | Privilege Escalation | privilege | CWE-250 |
| `PRIV-007` | Privileged account manipulation | Privilege Escalation | rules | CWE-269 |
| `PRIV-008` | Password manipulation | Privilege Escalation | rules | CWE-269 |
| `SHELL-001` | Bash reverse shell | Malicious Code | rules | CWE-506 |
| `SHELL-002` | Netcat reverse shell | Malicious Code | rules | CWE-506 |
| `SHELL-003` | Python reverse shell | Malicious Code | rules | CWE-506 |
| `SHELL-004` | Socat shell | Malicious Code | rules | CWE-506 |
| `SHELL-005` | Perl reverse shell | Malicious Code | rules | CWE-94 |
| `SHELL-006` | PHP reverse shell | Malicious Code | rules | CWE-94 |
| `SHELL-007` | Ruby/Lua/AWK reverse shell | Malicious Code | rules | CWE-94 |
| `SHELL-008` | Node.js reverse shell | Malicious Code | rules | CWE-94 |
| `SHELL-009` | OpenSSL-encrypted reverse shell | Malicious Code | rules | CWE-94 |
| `SHELL-010` | Named-pipe (mkfifo) reverse shell | Malicious Code | rules | CWE-94 |
| `SHELL-011` | Busybox/telnet/ncat-ssl shell | Malicious Code | rules | CWE-94 |
| `TAMPER-001` | Auth database write | Privilege Escalation | rules | CWE-269 |
| `TAMPER-002` | doas/sudoers nopasswd grant | Privilege Escalation | rules | CWE-269 |
| `TAMPER-005` | PAM tampering | Privilege Escalation | rules | CWE-287 |
| `TAMPER-011` | pacman signature downgrade | Malicious Code | rules | CWE-347 |
| `TI-VT-001` | VirusTotal flags a source artifact | Malicious Code | threat_intel _(opt-in)_ | CWE-506 |
| `TI-URLHAUS-001` | URLhaus lists a source URL | Malicious Code | threat_intel _(opt-in)_ | CWE-494 |

### HIGH severity

| Code | Name | Category | Detector | CWE |
|------|------|----------|----------|-----|
| `CHK-001` | No checksums for sources | Cryptography | checksum | CWE-354 |
| `CHK-005` | All non-VCS sources use SKIP | Cryptography | checksum | CWE-354 |
| `CHK-006` | Checksum count mismatch | Configuration | checksum | - |
| `CRED-004` | Cloud / CI credential file access | Credential Theft | rules | CWE-522 |
| `CRED-008` | Environment/secret dump | Credential Theft | rules | CWE-522 |
| `DEEP-002` | Large embedded encoded blob | Obfuscation | deep | CWE-506 |
| `DEP-001` | Provides a core package name (dependency confusion) | Suspicious Metadata | metadata | CWE-427 |
| `DEP-003` | Package index/registry override | Dependencies | rules | CWE-494 |
| `ENV-002` | PATH manipulation | Malicious Code | rules | CWE-426 |
| `EXEC-006` | sqlite3 shell-command execution | Malicious Code | rules | CWE-94 |
| `EXEC-007` | make reads a Makefile from stdin | Command Injection | rules | CWE-94 |
| `EXFIL-006` | HTTP upload exfiltration | Data Exfiltration | rules | CWE-200 |
| `EXFIL-007` | wget POST exfiltration | Data Exfiltration | rules | CWE-200 |
| `EXFIL-009` | Anonymous file-drop / tunnel host | Data Exfiltration | rules | CWE-200 |
| `FUNC-001` | Network access in a build function | Network Security | pattern | - |
| `HIDDEN-001` | Hidden file creation in home | Malicious Code | rules | - |
| `HIDDEN-002` | Tmp directory execution | Malicious Code | rules | - |
| `HIDDEN-003` | Binary in non-standard location | Malicious Code | rules | - |
| `INSTALL-002` | Binary execution in install script | Malicious Code | rules | CWE-94 |
| `META-003` | Replaces/conflicts a core or security package | Suspicious Metadata | metadata | CWE-1357 |
| `OBF-001` | Base64 decoding | Obfuscation | rules | CWE-506 |
| `OBF-002` | Eval usage | Command Injection | rules | CWE-95 |
| `OBF-003` | Hex-encoded payload | Obfuscation | rules | CWE-506 |
| `OBF-005` | Gzip decode execution | Obfuscation | rules | CWE-94 |
| `OBF-006` | Quote-splitting / character obfuscation | Obfuscation | rules | CWE-506 |
| `OBF-007` | printf character assembly | Obfuscation | rules | CWE-506 |
| `OBF-008` | Alternate-encoding decode | Obfuscation | rules | CWE-506 |
| `OBF-011` | Interpreter here-string execution | Obfuscation | rules | CWE-94 |
| `PERSIST-003` | Cron job creation | Persistence | rules | - |
| `PERSIST-005` | XDG autostart creation | Persistence | rules | - |
| `PRIV-005` | Kernel module operations | Privilege Escalation | privilege | - |
| `PRIV-006` | Sudo in an install hook | Privilege Escalation | privilege | CWE-250 |
| `PROV-001` | Package gained risky behavior | Suspicious Metadata | provenance | CWE-506 |
| `SRC-002` | Suspicious source domain | Network Security | source | - |
| `SRC-003` | Raw IP address in source URL | Network Security | source | - |
| `SRC-004` | URL shortener in source | Network Security | source | - |
| `SRC-009` | Obfuscated IP in URL | Network Security | rules | CWE-94 |
| `TAMPER-013` | Security control disabled | Malicious Code | rules | CWE-693 |
| `TAMPER-017` | CA trust anchor injection | Malicious Code | rules | CWE-295 |
| `TRUST-001` | pacman keyring poisoning | Malicious Code | rules | CWE-494 |
| `URL-001` | Raw IP in URL | Network Security | rules | - |
| `URL-002` | URL shortener | Network Security | rules | - |
| `URL-003` | Dynamic DNS domain | Network Security | rules | - |

### MEDIUM severity

| Code | Name | Category | Detector | CWE |
|------|------|----------|----------|-----|
| `CHK-002` | MD5 checksums used | Cryptography | checksum | CWE-328 |
| `CHK-003` | SHA1 checksums used | Cryptography | checksum | CWE-328 |
| `CHK-004` | Some sources use SKIP checksum | Cryptography | checksum | CWE-354 |
| `CHK-008` | Malformed or wrong-length checksum | Cryptography | checksum | CWE-354 |
| `EXEC-005` | Detached background execution | Malicious Code | rules | CWE-506 |
| `META-005` | install= points outside the package | Suspicious Metadata | metadata | CWE-426 |
| `META-006` | backup= of a security-sensitive file | Suspicious Metadata | metadata | CWE-426 |
| `OBF-004` | String concatenation obfuscation | Obfuscation | rules | - |
| `PRIV-004` | Capabilities being set | Privilege Escalation | privilege | CWE-250 |
| `SRC-001` | Insecure source/transport protocol | Network Security | source | CWE-319 |
| `SRC-005` | No sources with a build function | Configuration | source | - |
| `TRUST-002` | GPG key import at build time | Malicious Code | rules | CWE-494 |

### LOW severity

| Code | Name | Category | Detector | CWE |
|------|------|----------|----------|-----|
| `META-001` | Provides impersonation | Suspicious Metadata | rules | - |
| `META-002` | validpgpkeys declared but no signature verified | Suspicious Metadata | metadata | CWE-347 |
| `META-004` | epoch set (forces upgrade over the repo version) | Suspicious Metadata | metadata | - |
| `SRC-006` | VCS source from non-standard host | Network Security | source | - |
| `SRC-007` | VCS source not pinned to a commit | Network Security | source | CWE-494 |
| `SRC-008` | Source host differs from upstream url host | Network Security | source | - |