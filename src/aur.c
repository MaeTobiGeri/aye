#include "aur.h"
#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


typedef struct { char *data; size_t len; } Buf;

static size_t write_cb(void *ptr, size_t sz, size_t nmemb, void *ud) {
    Buf *b = ud;
    size_t add = sz * nmemb;
    b->data = realloc(b->data, b->len + add + 1);
    if (!b->data) return 0;
    memcpy(b->data + b->len, ptr, add);
    b->len += add;
    b->data[b->len] = '\0';
    return add;
}

static char *http_get(const char *url) {
    CURL *c = curl_easy_init();
    if (!c) return NULL;
    Buf b = {NULL, 0};
    curl_easy_setopt(c, CURLOPT_URL, url);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_cb);
    curl_easy_setopt(c, CURLOPT_WRITEDATA, &b);
    curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_TIMEOUT, 30L);
    curl_easy_setopt(c, CURLOPT_USERAGENT, "aye/0.1");
    CURLcode rc = curl_easy_perform(c);
    curl_easy_cleanup(c);
    if (rc != CURLE_OK) { free(b.data); return NULL; }
    return b.data;
}


static const char *jfind(const char *json, const char *key) {
    char needle[128];
    snprintf(needle, sizeof needle, "\"%s\"", key);
    const char *p = strstr(json, needle);
    if (!p) return NULL;
    p += strlen(needle);
    while (*p == ' ' || *p == ':' || *p == ' ') p++;
    return p;
}

static char *jstring(const char *p) {
    if (!p || *p != '"') return NULL;
    p++;
    const char *end = p;
    while (*end && *end != '"') {
        if (*end == '\\') end++; 
        if (*end) end++;
    }
    size_t len = end - p;
    char *s = malloc(len + 1);
    memcpy(s, p, len);
    s[len] = '\0';
    return s;
}

static char **jstring_array(const char *p, int *n) {
    *n = 0;
    if (!p || *p != '[') return NULL;
    p++;
    char **arr = NULL;
    while (*p && *p != ']') {
        while (*p == ' ' || *p == ',') p++;
        if (*p == '"') {
            char *s = jstring(p);
            if (s) {
                arr = realloc(arr, (*n + 1) * sizeof(char *));
                arr[(*n)++] = s;
            }
            p++;
            while (*p && *p != '"') { if (*p == '\\' && p[1]) p++; p++; }
            if (*p == '"') p++;
        } else {
            p++;
        }
    }
    return arr;
}


static const char *next_object(const char *p) {
    while (*p && *p != '{') p++;
    return *p ? p : NULL;
}

static const char *end_object(const char *p) {
    int depth = 0;
    while (*p) {
        if (*p == '{') depth++;
        else if (*p == '}') { depth--; if (!depth) return p; }
        else if (*p == '"') { p++; while (*p && *p != '"') { if (*p=='\\') p++; p++; } }
        p++;
    }
    return NULL;
}

static AurPkg parse_result_obj(const char *obj, size_t len) {
    AurPkg pkg = {0};
    char *buf = strndup(obj, len);

    const char *p;
    p = jfind(buf, "Name");       pkg.name        = jstring(p);
    p = jfind(buf, "Version");    pkg.version     = jstring(p);
    p = jfind(buf, "Description");pkg.description = jstring(p);
    p = jfind(buf, "Depends");
    if (p && *p == '[')
        pkg.depends = jstring_array(p, &pkg.ndepends);

    free(buf);
    return pkg;
}

static AurPkg *parse_results(const char *json, int *count) {
    *count = 0;
    const char *results = jfind(json, "results");
    if (!results || *results != '[') return NULL;

    AurPkg *pkgs = NULL;
    const char *p = results + 1;
    while ((p = next_object(p)) != NULL) {
        const char *end = end_object(p);
        if (!end) break;
        AurPkg pkg = parse_result_obj(p, end - p + 1);
        if (pkg.name) {
            pkgs = realloc(pkgs, (*count + 1) * sizeof(AurPkg));
            pkgs[(*count)++] = pkg;
        }
        p = end + 1;
    }
    return pkgs;
}


AurPkg *aur_search(const char *query, int *count) {
    char url[512];

    snprintf(url, sizeof url,
        "https://aur.archlinux.org/rpc/v5/search/%s?by=name", query);
    
    char *json = http_get(url);
    
    if (!json) 
    { 
        *count = 0; 
        return NULL; 
    }

    AurPkg *pkgs = parse_results(json, count);
    
    free(json);
    return pkgs;
}

AurPkg *aur_info(const char *name) {
    char url[512];

    snprintf(url, sizeof url,
        "https://aur.archlinux.org/rpc/v5/info?arg[]=%s", name);
    char *json = http_get(url);
    if (!json) return NULL;
    
    int count = 0;
    AurPkg *pkgs = parse_results(json, &count);
    free(json);

    if (count == 0) 
    { 
        free(pkgs); 
        return NULL; 
    }
    AurPkg *pkg = malloc(sizeof(AurPkg));
    *pkg = pkgs[0];

    for (int i = 1; i < count; i++) 
    {
        aur_pkg_free(&pkgs[i]);
    }
    free(pkgs);
    return pkg;
}

void aur_pkg_free(AurPkg *pkg) {
    if (!pkg) return;

    free(pkg->name);
    free(pkg->version);
    free(pkg->description);

    for (int i = 0; i < pkg->ndepends; i++) 
    {
        free(pkg->depends[i]);
    }

    free(pkg->depends);
}

void aur_free(AurPkg *pkgs, int count) {
    for (int i = 0; i < count; i++) aur_pkg_free(&pkgs[i]);
    free(pkgs);
}
