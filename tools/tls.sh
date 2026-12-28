#!/bin/bash
# Builds the encryption and web request libraries for the headset into ./tls: tools/tls.sh <ndk folder>
set -euo pipefail
OPENSSL_TAG=openssl-3.5.9 OPENSSL_COMMIT=45e844fa2a14ec92d146bd8f5778ac130b6625fb # 3.5 gets fixes until 2030
CURL_TAG=curl-8_24_0 CURL_COMMIT=e84766b621302deca6061aa5687a24e73bfaabbe
export ANDROID_NDK_ROOT=$1
out=$(cd "$(dirname "$0")/.." && pwd)/tls; work=$(mktemp -d)
export PATH="$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin:$PATH"
get() { git -c advice.detachedHead=false clone -q --depth 1 -b "$2" "https://github.com/$1" "$work/$3"; [ "$(git -C "$work/$3" rev-parse HEAD)" = "$4" ] || { echo "$1 is not what it should be"; exit 1; }; }
get openssl/openssl $OPENSSL_TAG openssl $OPENSSL_COMMIT
get curl/curl $CURL_TAG curl $CURL_COMMIT
cd "$work/openssl"
./Configure android-arm64 -D__ANDROID_API__=24 -fPIC -fvisibility=hidden --prefix="$work/ssl" --libdir=lib \
  no-shared no-tests no-apps no-docs no-module no-legacy no-engine no-comp no-ui-console no-dtls no-srp no-psk no-quic >/dev/null
make -s -j"$(nproc)" build_libs >/dev/null
make -s install_dev >/dev/null
cmake -S "$work/curl" -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_ROOT/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-24 -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DBUILD_SHARED_LIBS=OFF -DBUILD_STATIC_LIBS=ON -DBUILD_CURL_EXE=OFF \
  -DBUILD_TESTING=OFF -DBUILD_LIBCURL_DOCS=OFF -DBUILD_MISC_DOCS=OFF -DENABLE_CURL_MANUAL=OFF -DHTTP_ONLY=ON -DCURL_USE_OPENSSL=ON \
  -DOPENSSL_INCLUDE_DIR="$work/ssl/include" -DOPENSSL_SSL_LIBRARY="$work/ssl/lib/libssl.a" -DOPENSSL_CRYPTO_LIBRARY="$work/ssl/lib/libcrypto.a" \
  -DCURL_USE_LIBPSL=OFF -DCURL_USE_LIBSSH2=OFF -DUSE_NGHTTP2=OFF -DUSE_LIBIDN2=OFF -DCURL_ZLIB=OFF -DCURL_BROTLI=OFF -DCURL_ZSTD=OFF \
  -DENABLE_THREADED_RESOLVER=ON -DCURL_CA_BUNDLE=none -DCURL_CA_PATH=none >/dev/null
cmake --build "$work/build" >/dev/null
rm -rf "$out"; mkdir -p "$out/include/libcurl"
cp "$work/ssl/lib/libssl.a" "$work/ssl/lib/libcrypto.a" "$(find "$work/build" -name 'libcurl*.a' | head -1)" "$out/"
cp -r "$work/curl/include/curl" "$out/include/libcurl/shared"
ls -la "$out"; strings "$out/libcrypto.a" | grep -m1 -E '^OpenSSL [0-9]'
rm -rf "$work"
