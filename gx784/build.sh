#!/bin/sh
# In an activated ESP-IDF 5.5.4 shell.
set -eu
cd "$(dirname "$0")"
export ESP_IDF_VERSION=5.5
exec idf.py "$@"
