# shot.sh <svg> <png>: transparent where nothing is drawn
printf '<body style="margin:0;overflow:hidden">' > $1.html; cat $1 >> $1.html
google-chrome --headless --no-sandbox --disable-gpu --hide-scrollbars --user-data-dir=/tmp/tun/chr$(basename $1) --default-background-color=00000000 --window-size=1920,1080 --screenshot=$2 file://$(realpath $1.html) >/dev/null 2>&1
