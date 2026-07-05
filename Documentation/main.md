# AUR HELPER

**A security-focused, fully configurable AUR helper. The two pillars that set it apart:  
everything runs in a sandbox first, and almost everything is configurable. The project is writen in C**

* * *

## Core Concept

-   **Sandboxed builds: All AUR downloads are built inside a virtual environment (sandbox)  
    and the _resulting artifacts_ are copied over to the system. `makepkg` / PKGBUILD code  
    never executes directly on the host. The host only ever sees the finished package.**
-   **Network-isolated by default: The build sandbox runs in its own network namespace with  
    _no network access at all_. The sources are fetched and verified up front, then the build  
    happens offline. Anything that tries to phone home mid-build fails loudly instead of  
    succeeding silently — which kills an entire class of supply-chain tricks. Network access  
    can be whitelisted per package when a build genuinely needs it.**
-   **Lua-based configuration: The whole helper is configured through Lua config files.  
    Lua gives you real logic — conditionals, functions, per-package overrides — not just  
    a static key/value file. (Think `wezterm` / `neovim` style config.)**
-   **Percentage-based risk evaluation: Every signal (sources, maintainer, package age,  
    comments, PKGBUILD checks, …) contributes a weighted score. The helper produces a single  
    trust percentage rather than a binary pass/fail, so the user sees nuance instead of a  
    flat "blocked". All weights are configurable.**
-   **Optional AI review: A local AI model _or_ a model behind a custom API (endpoint set in  
    the config) can review the files when enabled. This is off by default and not  
    installed by default — it's strictly opt-in.**

* * *

## Features

-   **PKGBUILD security checks: Static analysis against the built-in detection rules  
    (see `checks.md`). Catches reverse shells, credential theft, obfuscation, persistence,  
    exfiltration, privilege escalation, and more.**
-   **AUR search & suggestions: Search the AUR with auto-suggestions of matching packages,  
    typo correction, and ranking that can optionally factor in the trust score.**
-   **Malicious-package warnings: When something in the AUR is flagged as malicious, the user  
    gets a clear warning and a choice — never a silent abort, never a silent install.**
-   **Recursive dependency scanning: If a package pulls in other AUR dependencies, those are  
    scanned recursively with the same rules and the same trust scoring.**
-   **Diff-review on updates: Updating a package isn't a blind re-install. The helper shows a  
    clean diff of the PKGBUILD and every called file since the version you last installed,  
    with new detection hits highlighted inline, and surfaces the score delta — "this package  
    was 94% last time, it's 71% now, here's exactly what changed." (See `checks.md`.)**
-   **Trust decay: A score isn't valid forever. Reviews age out toward "needs re-review" over  
    a configurable window, so a package that was scanned eight months ago gets re-evaluated  
    instead of riding on a stale verdict.**

* * *

## Configuration Philosophy

**Make basically everything configurable. The user should be able to turn off most things,  
tune the weights, and override behavior per package.**

-   **Toggle individual checks on/off**
-   **Adjust the weight each signal has in the trust percentage**
-   **Set the trust thresholds (auto-allow / warn / block)**
-   **Define the minimum package age before a warning fires**
-   **Set the AI endpoint, model, and whether AI review runs at all**
-   **Per-package and per-maintainer allowlists / overrides**
-   **Sane, safe defaults **


### Lua hooks / lifecycle events

**Because the config is real Lua, you can hook into the helper's lifecycle.** Register a Lua  
function against a lifecycle event and it fires at exactly that point — log it, notify on it,  
run an extra check, abort the run, whatever you want:

-   **`pre_build`** — before the sandbox build starts
-   **`post_scan`** — after the static analysis, with the findings available
-   **`on_critical`** — when a `CRITICAL` finding lands (e.g. fire a desktop notification or  
    push to a log server)
-   **`pre_install`** — right before artifacts are copied to the host

This turns the helper from a fixed pipeline into something the user can genuinely program  
around, without forking it.

### Custom scoring functions in Lua

**Tuning weights is the easy lever. Replacing the math is the power lever.** The default  
score-combination logic is just one Lua function, and an advanced user can override it  
entirely — feed in the raw signals and return whatever final trust number their own threat  
model calls for. Most people will only ever touch the weights; the door to replacing the  
whole rollup is there for those who want it.

* * *

## UX & Workflow

-   **Interactive TUI review screen — For the "warn and ask" path**, an interactive terminal  
    UI: the PKGBUILD (and called files) scrollable on one side, the findings list on the  
    other, with keybinds to allow, block, or override per finding. Reviewing a flagged package  
    becomes a real workflow instead of a wall of scrollback.
-   **Offline-first mode — One flag disables _everything_ that touches the network**: AI  
    review, online escalation, threat-intel lookups, maintainer scraping. For air-gapped  
    boxes and privacy-conscious users who want the static analysis and nothing that reaches  
    out. (This is the same isolation the build sandbox already enforces, lifted to a global  
    switch.)

* * *
