# Copilot instructions for OpenBerry Maps

Native BlackBerry 10 app (Cascades, Qt 4.8). Read `docs/adr/0001-open-services-instead-of-google.md` first.

## Hard constraints (the CI build fails otherwise)
- CI builds with the XIAZY toolchain (`.github/workflows/build.yml`, `app/CMakeLists.txt`): `bb10-c++` uses
  `-std=gnu++98 -fno-exceptions -fno-rtti` and the Dinkumware C++03 library.
  - No C++11 library features: no `<array>`, `std::unordered_map`, `std::to_string`, smart pointers, lambdas in new code.
  - No `try`/`throw`.
- Qt 4 APIs only: `QUrl::addQueryItem`/`encodedQuery`, no `QUrlQuery`, no `QStringLiteral`, string-based `connect(SIGNAL(), SLOT())`.
- New `Q_OBJECT` headers must be added to `qt4_wrap_cpp` in `app/CMakeLists.txt`; new `.cpp` files to `add_executable`.
  When parallel PRs touch these lists, merge `dev` in and keep the union.
- No new third-party dependencies; TLS goes through the vendored mbedTLS (`third_party/mbedtls`) via `TlsNetworkAccessManager`.
- Public services (Valhalla, Photon, Nominatim, tile servers): keep a descriptive User-Agent, low request volume, no bulk download.

## Conventions
- Do not edit `PROGETTO.md` (upstream design notes, Italian).
- Keep each PR scoped to its issue; English PR descriptions.
