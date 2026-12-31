# Third-party source

[nlohmann/json v3.11.3](https://github.com/nlohmann/json/tree/v3.11.3) (`json.hpp`)
and its MIT license are shared from `../ServerSync/third_party/json.hpp` and
`../ServerSync/third_party/LICENSE.MIT` rather than duplicated here.

SDL headers are system-provided or fetched separately into ignored build output
by `scripts/setup-native-sdl.sh`, which verifies the pinned archive checksum and
retains SDL's license. Other libraries are system dependencies, not vendored.
