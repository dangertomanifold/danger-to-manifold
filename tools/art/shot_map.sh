# shot.sh <svg> <png> <scale>
printf '<body style="margin:0;background:#000;overflow:hidden">' > $1.html; cat $1 >> $1.html
google-chrome --headless --no-sandbox --disable-gpu --hide-scrollbars --window-size=1920,1080 --force-device-scale-factor=$3 --screenshot=$2 file://$(realpath $1.html) 2>&1 | grep -i written
