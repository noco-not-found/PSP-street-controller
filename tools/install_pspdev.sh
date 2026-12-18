#!/bin/bash
set -ex
apt-get update
apt-get install -y build-essential cmake pkgconf libreadline8 libusb-0.1-4 libarchive-tools fakeroot wget || apt-get install -y build-essential cmake pkgconf libreadline-dev libusb-1.0-0 libarchive-tools fakeroot wget
cd /tmp
wget -nv https://github.com/pspdev/pspdev/releases/latest/download/pspdev-ubuntu-latest-x86_64.tar.gz
tar -xzf pspdev-ubuntu-latest-x86_64.tar.gz -C /usr/local || tar -xvf pspdev-ubuntu-latest-x86_64.tar.gz -C /usr/local
rm pspdev-ubuntu-latest-x86_64.tar.gz
