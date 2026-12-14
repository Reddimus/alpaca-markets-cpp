#!/usr/bin/env bash
set -euo pipefail

script_dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
awk -F 'VERSION |LANGUAGES' '
    /^project\(alpaca_markets / {
        gsub(/[ \t]/, "", $2)
        print $2
        exit
    }
' "${script_dir}/../CMakeLists.txt"
