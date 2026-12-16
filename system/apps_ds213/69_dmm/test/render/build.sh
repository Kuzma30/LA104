#!/bin/bash
# the host renderer of the multimeter: ./host <disk dir> <script> <out prefix>
set -e
cd "$(dirname "$0")"
S=../../../..
g++ -O1 -g -w $SAN -std=c++17 -D DS203 -fpermissive -I $S/os_platform/common/include -I $S/os_host/source \
  -o host host.cpp ../../source/main.cpp $S/os_host/source/bios/lcd.cpp spf.cpp
