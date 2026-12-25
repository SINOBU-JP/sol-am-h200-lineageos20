Source changes for the unofficial LineageOS 20 build for SKT SOL (TCL AM-H200, idol3)
Base ROM: GloDroidCommunity/qcom-msm8916-series, lineageos20 idol3 6.10 android13_r75 (2024-09-06), Apache-2.0
  https://github.com/GloDroidCommunity/qcom-msm8916-series

Component      Upstream and commit                                                        License
kernel         https://github.com/vknecht/msm8916-mainline-linux  e7921825c               GPL-2.0
  apply 0001 then 0002. imx214-module is built as an external module. The kernel Image is
  the unmodified one of the base ROM; the DTB and the changed modules are ours.
libcamera      https://github.com/libcamera-org/libcamera  aa0a91c (v0.5.2)               LGPL-2.1+
  uses libexif 0.6.26, libjpeg-turbo 3.2.0, libyuv, libyaml 0.2.5 (unmodified)
tinyhal        https://github.com/vknecht/tinyhal  3408260                                Apache-2.0
mm-radio       https://github.com/GloDroid/mm-radio  4149a69                              see upstream
FMRadio        https://github.com/LineageOS/android_packages_apps_FMRadio  1d304d4        Apache-2.0
solfmd         own code (FM radio daemon)                                                 Apache-2.0
vendor-files   own configuration files                                                    Apache-2.0

Two IMX214 sensor modes (2104x1184, 2104x1560) use register values read from the phone's stock camera library.
Modem, Wi-Fi and Bluetooth firmware is not included; the ROM loads it from the phone's own partitions.
