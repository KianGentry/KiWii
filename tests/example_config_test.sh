#!/bin/sh
set -eu
unset MKWII_SERVER_NAME MKWII_ADVERTISED_ADDRESS
set -a
. "$1"
test "$(printenv MKWII_SERVER_NAME)" = "My MKWii Server"
test "$(printenv MKWII_ADVERTISED_ADDRESS)" = "192.0.2.10"
