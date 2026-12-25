#!/usr/bin/env bash
# Stamps the version and builds a repository with CMake and Ninja in Release, the Linux twin of Invoke-CMakeBuild.ps1.
# The output is kept in build.log of the build folder, where describe_failure.py finds the errors.
# Usage: build-cmake.sh <repo-dir> [--version-script <path in repo>] [--target <name>]... [-- <cmake configure args>]
set -euo pipefail

repo_dir=$1
shift
version_script=Build/Git/UpdateVersion.sh
targets=()
cmake_args=()
while [ $# -gt 0 ]; do
	case $1 in
		--version-script) version_script=$2; shift 2 ;;
		--target) targets+=("$2"); shift 2 ;;
		--) shift; cmake_args=("$@"); break ;;
		*) echo "Unknown argument: $1" >&2; exit 2 ;;
	esac
done

# The version scripts are stored with CRLF, which bash does not run; git is told the converted copies are unchanged
for script in "$repo_dir"/Build/Git/*.sh; do
	sed -i 's/\r$//' "$script"
	git -C "$repo_dir" update-index --assume-unchanged "${script#"$repo_dir"/}"
done

version_path="$repo_dir/$version_script"
if [ -f "$version_path" ]; then
	(cd "$(dirname "$version_path")" && "./$(basename "$version_path")")
fi

build_dir="$repo_dir/Build/CMake/build-release"
launcher=()
if command -v sccache > /dev/null; then
	launcher=(-DCMAKE_C_COMPILER_LAUNCHER=sccache -DCMAKE_CXX_COMPILER_LAUNCHER=sccache)
fi

mkdir -p "$build_dir"
build_log="$build_dir/build.log"
cmake -S "$repo_dir/Build/CMake" -B "$build_dir" -GNinja -DCMAKE_BUILD_TYPE=Release "${launcher[@]}" "${cmake_args[@]}" 2>&1 | tee "$build_log"

build_args=(--build "$build_dir")
if [ ${#targets[@]} -gt 0 ]; then
	build_args+=(--target "${targets[@]}")
fi
cmake "${build_args[@]}" 2>&1 | tee -a "$build_log"
