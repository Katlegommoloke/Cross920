#!/bin/sh
set -eu

project_dir=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
token_file="$project_dir/.cross920-build-token"
if [ ! -f "$token_file" ]; then
    /usr/bin/openssl rand -hex 16 > "$token_file"
    chmod 600 "$token_file"
fi
token=$(tr -d '\r\n' < "$token_file")

cmake -S "$project_dir" -B "$project_dir/build-windows" \
    -DCMAKE_TOOLCHAIN_FILE="$project_dir/bridge/windows/toolchains/x86_64-w64-mingw32.cmake" \
    -DBUILD_MAC_APP=OFF -DBUILD_WINDOWS_PROXY=ON -DBUILD_TESTING=OFF \
    -DCROSS920_AUTH_TOKEN="$token" -DCMAKE_BUILD_TYPE=Release
cmake --build "$project_dir/build-windows" --parallel 1
cmake -E make_directory "$project_dir/artifacts"
cmake -E copy "$project_dir/build-windows/dinput8.dll" "$project_dir/artifacts/dinput8.dll"
cmake -E copy "$project_dir/build-windows/cross920-diag.exe" "$project_dir/artifacts/cross920-diag.exe"

cmake -S "$project_dir" -B "$project_dir/build-macos" \
    -DBUILD_MAC_APP=ON -DBUILD_WINDOWS_PROXY=OFF -DBUILD_TESTING=ON \
    -DCROSS920_AUTH_TOKEN="$token" -DCMAKE_BUILD_TYPE=Release
cmake -E remove_directory "$project_dir/build-macos/Cross920.app"
cmake --build "$project_dir/build-macos" --parallel 1
ctest --test-dir "$project_dir/build-macos" --output-on-failure
/usr/bin/xattr -cr "$project_dir/build-macos/Cross920.app"
/usr/bin/codesign --force --deep --sign - "$project_dir/build-macos/Cross920.app"
/usr/bin/codesign --verify --deep --strict "$project_dir/build-macos/Cross920.app"

package_tmp=$(mktemp -d "${TMPDIR:-/tmp}/cross920-package.XXXXXX")
/usr/bin/ditto --norsrc "$project_dir/build-macos/Cross920.app" "$package_tmp/Cross920.app"
/usr/bin/xattr -cr "$package_tmp/Cross920.app"
/usr/bin/codesign --force --deep --sign - "$package_tmp/Cross920.app"
/usr/bin/codesign --verify --deep --strict "$package_tmp/Cross920.app"
cmake -E make_directory "$project_dir/dist"
/usr/bin/ditto -c -k --norsrc --keepParent "$package_tmp/Cross920.app" "$project_dir/dist/Cross920-0.5.7.zip"
/bin/rm -rf "$package_tmp"

echo "Built: $project_dir/build-macos/Cross920.app"
echo "Packaged: $project_dir/dist/Cross920-0.5.7.zip"
