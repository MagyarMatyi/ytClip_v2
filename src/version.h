/* Shared version / branding information (used by C sources and by the .rc files). */
#ifndef YTCLIP_VERSION_H
#define YTCLIP_VERSION_H

#define APP_NAME_STR       "YtClip"
#define APP_VERSION_STR    "1.0.0"
#define APP_VERSION_MAJOR  1
#define APP_VERSION_MINOR  0
#define APP_VERSION_PATCH  0
#define APP_PUBLISHER_STR  "YtClip contributors"
/* TODO: replace with your real repository URL before publishing */
#define APP_URL_STR        "https://github.com/your-username/ytclip"

#ifndef RC_INVOKED
#define YT_WIDEN2(x) L##x
#define YT_WIDEN(x)  YT_WIDEN2(x)
#define APP_NAME       YT_WIDEN(APP_NAME_STR)
#define APP_VERSION    YT_WIDEN(APP_VERSION_STR)
#define APP_PUBLISHER  YT_WIDEN(APP_PUBLISHER_STR)
#define APP_URL        YT_WIDEN(APP_URL_STR)
#endif

#endif
