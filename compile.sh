#!/bin/bash
# Compiles YTune from the sources next to this file, on Linux or WSL: bash compile.sh
# The folders it needs come from the environment, or from a local.env file next to this one. See README.md.
set -euo pipefail
D=$(cd "$(dirname "$0")" && pwd)
[ -f "$D/local.env" ] && source "$D/local.env"
: "${PS5_PAYLOAD_SDK:?the PS5 payload SDK}" "${YTRADIO:?a checkout of miami-ytradio}"
: "${FFMPEG_MIN:?where its build-ffmpeg.sh installed FFmpeg}" "${PORTS:?PS5 builds of curl, OpenSSL and friends}"
export PS5_PAYLOAD_SDK
DIST=${DIST:-$D/dist}
mkdir -p "$DIST"
python3 "$D/tests/noapptest.py"
python3 "$D/tests/brandtest.py"
python3 "$D/tests/listtest.py"
python3 "$D/tests/slottest.py"
python3 "$D/tests/placetest.py"
node "$D/tests/cardtest.js" >/tmp/cardtest.log & cardtest=$!
g++ -std=c++17 -I"$D/app" "$D/tests/tidy_test.cpp" -o /tmp/tidytest && /tmp/tidytest >/tmp/tidytest.log || { cat /tmp/tidytest.log; exit 1; }
Y=$YTRADIO/vendor/yt
gcc -c "$Y/third_party/yyjson/yyjson.c" -o /tmp/yyjson_test.o
g++ -std=c++17 -I"$D/app" -I"$Y" "$D/tests/library_test.cpp" /tmp/yyjson_test.o -o /tmp/libtest && /tmp/libtest
B=${BUILD:-/tmp/ytune-build}
rm -rf "$B" && mkdir -p "$B" && cp -r "$D/card" "$B/card"
# the card installer, as one object
(cd "$B/card/payload" && bash obj.sh)
(cd "$B/card" && { "$PS5_PAYLOAD_SDK/bin/prospero-ld" -r main.o server.o -o card.o 2>/dev/null || ld.lld-18 -r main.o server.o -o card.o; }
 "$(command -v llvm-objcopy || command -v llvm-objcopy-18 || command -v objcopy)" --keep-global-symbol=card_main --keep-global-symbol=msn_card_ready card.o)
# the music program
S="$D/app"
cp -r "$D/transport" "$B/transport"; REPO="$B/transport"
bash "$D/transport/connectd/modular/test.sh" >/tmp/transporttest.log 2>&1 & transporttest=$! # after the copy: it builds inside that folder
M=$YTRADIO
integration=$REPO/connectd/modular
sdk=$PS5_PAYLOAD_SDK
ff=$FFMPEG_MIN
ports=$PORTS
out="$B/out"
rm -rf "$out"; mkdir -p "$out/obj"
objects=() jobs_=()
cc="$sdk/bin/prospero-clang"; cxx="$sdk/bin/prospero-clang++"
inc=(-I"$ff/include" -I"$M/vendor/yt" -I"$M/src" -I"$M" -I"$S" -I"$ports/include")
add() { objects+=("$out/obj/$1.o"); }
"$cc" -O2 "${inc[@]}" -c "$M/src/console_curl.c" -o "$out/obj/console_curl.o"; add console_curl
"$cc" -O2 -I"$M/vendor/yt" -c "$M/vendor/yt/third_party/yyjson/yyjson.c" -o "$out/obj/yyjson.o"; add yyjson
"$cc" -O2 -c "$M/vendor/qrcodegen/qrcodegen.c" -o "$out/obj/qrcodegen.o"; add qrcodegen
for f in "$S/ytm_spotify.cpp" "$S/tv.cpp" "$M/src/account.cpp" "$S/source_retry.cpp" "$S/library.cpp" "$S/history.cpp" "$M/src/decode.cpp" "$M/src/http_curl.cpp" \
         "$M"/vendor/yt/yt/{types,http,innertube,decipher,log,auth}.cpp; do
  [ -f "$f" ] || continue
  n=$(basename "$f" .cpp)
  "$cxx" -std=c++20 -O2 -ffunction-sections -fdata-sections "${inc[@]}" -c "$f" -o "$out/obj/$n.o" & jobs_+=($!); add "$n"
done
source "$integration/build-transport.sh"
for j in "${jobs_[@]}"; do wait "$j"; done
wait "$cardtest" || { cat /tmp/cardtest.log; exit 1; }
wait "$transporttest" || { cat /tmp/transporttest.log; exit 1; }
"$cxx" -o "$out/ytmusic.elf" "${objects[@]}" "$B/card/card.o" -L"$ff/lib" -L"$ports/lib" \
  -Wl,--start-group -lavformat -lavcodec -lswresample -lavutil -lcurl -lpsl -lssl -lcrypto -lzstd -lz -liconv -Wl,--end-group \
  -lSceNet -lSceNotification -lSceSystemService -lSceUserService -lkernel_sys -lSceLibcInternal \
  -Wl,--wrap=fcntl -Wl,--gc-sections
"$sdk/bin/prospero-strip" --strip-debug "$out/ytmusic.elf"
cp "$out/ytmusic.elf" "$DIST/ytune-menu.elf"
ls -l "$out/ytmusic.elf"; readelf -d "$out/ytmusic.elf" | grep NEEDED
"$sdk/bin/prospero-clang++" -O2 -Wall "$D/app/open_page.cpp" -lkernel_sys -lSceSystemService -lSceUserService -o "$DIST/ytune-app.elf"
ls -l "$DIST"
