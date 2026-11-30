#!/bin/sh

dd if="/sdcard/rediviva_abl/abl_a.img" of=/dev/block/by-name/abl_a bs=1M
dd if="/sdcard/rediviva_abl/abl_b.img" of=/dev/block/by-name/abl_b bs=1M
