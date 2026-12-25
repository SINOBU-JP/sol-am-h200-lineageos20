#!/vendor/bin/sh
# SOL (AM-H200) fixes: GPU composition, and USB adb when the gadget is left unbound.
# usage: sol-fixup.sh [number of USB checks; default: run forever]
[ "$1" ] || /system/bin/service call SurfaceFlinger 1008 i32 1 >/dev/null
G=/config/usb_gadget/g1
n=0
while [ -z "$1" ] || [ $n -lt $1 ]; do
  n=$((n+1)); sleep 10
  [ "$(getprop init.svc.adbd)" = running ] || continue
  [ "$(getprop persist.sys.usb.config)" = adb ] || continue
  [ -z "$(cat $G/UDC)" ] || continue
  sleep 5; [ -z "$(cat $G/UDC)" ] || continue
  rm -f $G/configs/b.1/function*
  ln -s $G/functions/ffs.adb $G/configs/b.1/function0
  echo 0x4ee7 > $G/idProduct
  for i in 1 2 3 4 5 6; do echo ci_hdrc.0 > $G/UDC 2>/dev/null && break; sleep 1; done
done
