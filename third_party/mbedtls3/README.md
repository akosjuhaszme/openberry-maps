# mbedTLS 3.6.5 (vendored source)

- Upstream: https://github.com/Mbed-TLS/mbedtls, tag `v3.6.5` (commit e185d7fd85499c8ce5ca2a54f5cf8fe7dbe3f8df), LTS branch.
- Licence: Apache-2.0 OR GPL-2.0-or-later (`LICENSE`).
- Only `include/`, `library/*.c|*.h` and `LICENSE` are copied; built by `app/CMakeLists.txt` as a static library.
- `openberrymaps_mbedtls_config.h` is passed as `MBEDTLS_USER_CONFIG_FILE` (enables pthread threading).
- Why: several map/search/routing servers only accept TLS 1.3 (e.g. valhalla1.openstreetmap.de); the
  prebuilt mbedTLS 2.28 in `third_party/mbedtls` (still used by the qmake/Momentics `.pro` build) only speaks TLS 1.2.
