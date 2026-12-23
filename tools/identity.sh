#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
umask 077
host=${1:?Supply the device hostname without .local}
case "$host" in *[!a-z0-9-]*|-*|*-) exit 2;; esac
[ "${#host}" -le 32 ] && [ ! -e include/DeviceTLS.h ] && [ ! -e certs ] || exit 2
mkdir certs
cat >certs/request.cnf <<CONFIG
[req]
prompt=no
distinguished_name=dn
x509_extensions=ext
[dn]
CN=$host.local
[ext]
subjectAltName=DNS:$host.local,IP:192.168.4.1
basicConstraints=critical,CA:FALSE
keyUsage=critical,digitalSignature
extendedKeyUsage=serverAuth
CONFIG
openssl ecparam -name prime256v1 -genkey -noout -out certs/key.pem
openssl req -new -x509 -sha256 -days 365 -key certs/key.pem -config certs/request.cnf -out certs/device.pem
{
echo 'static const char certificate[] = R"PEM('
cat certs/device.pem
echo ')PEM";'
echo 'static const char privateKey[] = R"PEM('
cat certs/key.pem
echo ')PEM";'
} >include/DeviceTLS.h
openssl x509 -in certs/device.pem -noout -fingerprint -sha256
