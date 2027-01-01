// zrzuty.js <folder>: kazdy .html -> .png 1920 x 1080
const{chromium}=require('playwright'),fs=require('fs');(async()=>{const d=fs.realpathSync(process.argv[2]),b=await chromium.launch(),p=await b.newPage({viewport:{width:1920,height:1080},deviceScaleFactor:1});
for(const f of fs.readdirSync(d).filter(f=>f.endsWith('.html'))){await p.goto(`file://${d}/${f}`);await p.evaluate(()=>document.fonts.ready);await p.screenshot({path:`${d}/${f.replace('.html','.png')}`,omitBackground:true})}await b.close()})()
