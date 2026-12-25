#!/bin/bash
# Builds FMRadio-open.apk from src/ without an Android source tree
set -e
S=~/sol/src/fmradio-los/src; W=~/sol/build/fm/los; T=~/sol/build/fm/tools/bt/android-13; J=~/sol/build/fm/tools/pf/android-13/android.jar; L=$W/lib
rm -rf $W/work; mkdir -p $W/work/{gen,cls,dex}; cd $W/work
$T/aapt2 compile --dir $L/cv/res -o cv.zip; $T/aapt2 compile --dir $S/res -o app.zip
$T/aapt2 link -o base.apk -I $J --manifest $S/AndroidManifest.xml --min-sdk-version 26 --target-sdk-version 30 --auto-add-overlay --extra-packages androidx.cardview --java gen cv.zip -R app.zip
javac -nowarn -source 8 -target 8 -bootclasspath $J -cp $L/cv/classes.jar:$L/annotation-1.3.0.jar -d cls $(find $S/src gen -name '*.java') > javac.log 2>&1 || { cat javac.log; echo "compile failed"; exit 1; }
java -cp $T/lib/d8.jar com.android.tools.r8.D8 --release --lib $J --min-api 26 --output dex $(find cls -name '*.class') $L/cv/classes.jar $L/annotation-1.3.0.jar 2>&1 | grep -v 'Warning\|^$' | head || true
[ -f dex/classes.dex ]
(cd dex && zip -q ../base.apk classes*.dex)
$T/zipalign -f 4 base.apk aligned.apk
java -jar $T/lib/apksigner.jar sign --ks ~/sol/build/fm/app/sol.jks --ks-pass env:KSPW --out $W/FMRadio-open.apk aligned.apk
java -jar $T/lib/apksigner.jar verify $W/FMRadio-open.apk && ls -l $W/FMRadio-open.apk
