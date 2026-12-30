#!/bin/bash
# Builds a static curl 8.5.0 against OpenSSL 3.5.4 for Android arm64 API 24.
# Replaces the old combined libcurl archive that contained OpenSSL 1.1.1w.
set -euo pipefail
root=$(cd "$(dirname "$0")/.." && pwd)
ndk=${NDK:-$(cat "$root/ndkpath.txt")}
# QPM 2 may expose its downloaded NDK through a versioned symlink. OpenSSL's
# Android Configure script compares compiler paths against ANDROID_NDK_ROOT,
# so resolve the root to the same canonical path used by the tool binaries.
ndk=$(readlink -f "$ndk")
work=${TLS_WORK:-/tmp/tls-android}
mkdir -p "$work"
# That script also uses the path as a search pattern, so the + in NDK 30's folder name breaks it.
ln -sfn "$ndk" "$work/ndk"
ndk="$work/ndk"
toolchain="$ndk/toolchains/llvm/prebuilt/linux-x86_64/bin"
test -x "$toolchain/clang"
test -x "$toolchain/aarch64-linux-android24-clang"
export PATH="$toolchain:$PATH"
ar() { llvm-ar "$@"; }
export ANDROID_NDK_ROOT="$ndk"
echo "Using Android NDK: $ANDROID_NDK_ROOT"
echo "Using Android Clang: $(command -v clang)"

if [ ! -f "$work/openssl-3.5.4.tar.gz" ]; then
  curl -fL --retry 3 -o "$work/openssl-3.5.4.tar.gz" https://www.openssl.org/source/openssl-3.5.4.tar.gz
fi
echo "967311f84955316969bdb1d8d4b983718ef42338639c621ec4c34fddef355e99  $work/openssl-3.5.4.tar.gz" | sha256sum -c
if [ ! -f "$work/curl-8.5.0.tar.gz" ]; then
  curl -fL --retry 3 -o "$work/curl-8.5.0.tar.gz" https://curl.se/download/curl-8.5.0.tar.gz
fi
echo "05fc17ff25b793a437a0906e0484b82172a9f4de02be5ed447e0cab8c3475add  $work/curl-8.5.0.tar.gz" | sha256sum -c

rm -rf "$work/openssl-3.5.4" "$work/curl-8.5.0" "$work/out" "$work/combo"
tar -xf "$work/openssl-3.5.4.tar.gz" -C "$work"
tar -xf "$work/curl-8.5.0.tar.gz" -C "$work"

cd "$work/openssl-3.5.4"
./Configure android-arm64 -D__ANDROID_API__=24 --prefix="$work/out" --openssldir="$work/out/ssl" no-shared no-tests no-ui-console
make -j"$(nproc)"
make install_sw

cd "$work/curl-8.5.0"
./configure --host=aarch64-linux-android --with-openssl="$work/out" --enable-websockets --disable-shared --enable-static --without-libpsl --without-zlib --without-brotli --without-zstd --without-nghttp2 --disable-ldap --disable-ldaps --disable-rtsp --disable-dict --disable-telnet --disable-tftp --disable-pop3 --disable-imap --disable-smtp --disable-gopher --disable-mqtt --disable-manual --disable-docs CC=aarch64-linux-android24-clang CFLAGS="-fPIC -O2"
make -j"$(nproc)"

mkdir -p "$work/combo/curl" "$work/combo/ssl" "$work/combo/crypto"
(cd "$work/combo/curl" && ar x "$work/curl-8.5.0/lib/.libs/libcurl.a")
(cd "$work/combo/ssl" && ar x "$work/out/lib/libssl.a")
(cd "$work/combo/crypto" && ar x "$work/out/lib/libcrypto.a")
ar rcs "$work/combo/libcurl.a" "$work/combo/curl/"*.o "$work/combo/ssl/"*.o "$work/combo/crypto/"*.o
# grep without -q so strings can finish; pipefail would otherwise treat SIGPIPE as failure
strings "$work/combo/libcurl.a" | grep -F 'OpenSSL 3.5.4' >/dev/null
if strings "$work/combo/libcurl.a" | grep -F 'OpenSSL 1.1.1' >/dev/null; then
  echo "OpenSSL 1.1.1 is still in the combined archive" >&2
  exit 1
fi
mkdir -p "$root/extern/libs" "$root/extern/includes/libcurl"
rm -f "$root/extern/libs/libcurl.a"
cp "$work/combo/libcurl.a" "$root/extern/libs/libcurl.a"
rm -rf "$root/extern/includes/libcurl/shared"
cp -r "$work/curl-8.5.0/include/curl" "$root/extern/includes/libcurl/shared"
echo "Installed OpenSSL 3.5.4 libcurl for API 24"
