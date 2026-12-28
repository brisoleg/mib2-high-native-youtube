#!/usr/bin/env bash
# Makes a throw-away authority (ca.crt) and a server certificate for tests.      usage: test-certificate.sh FOLDER NAME
# Valid from two days ago: a unit without a clock counts from the day the program was built.
set -eu; cd "$1"; case $2 in *[a-z]*) alt=DNS:$2;; *) alt=IP:$2;; esac
from=$(date -u -d '2 days ago' +%Y%m%d%H%M%SZ); to=$(date -u -d '30 days' +%Y%m%d%H%M%SZ)
openssl req -x509 -newkey rsa:2048 -nodes -keyout ca.key -out ca.crt -not_before $from -not_after $to \
  -subj "/CN=MIBTube test" 2>/dev/null
openssl req -newkey rsa:2048 -nodes -keyout server.key -out server.csr -subj "/CN=$2" 2>/dev/null
openssl x509 -req -in server.csr -CA ca.crt -CAkey ca.key -CAcreateserial -not_before $from -not_after $to -out server.crt \
  -extfile <(echo "subjectAltName=$alt") 2>/dev/null
