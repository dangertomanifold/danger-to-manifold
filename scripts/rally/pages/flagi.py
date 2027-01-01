# The flags of the makers' countries and who is from where
FLAG={'jp':'<rect width="60" height="40" fill="#fff"/><circle cx="30" cy="20" r="12" fill="#d8142c"/>',
'de':'<rect width="60" height="40" fill="#1b1b1d"/><rect y="13.300" width="60" height="26.700" fill="#dd1212"/><rect y="26.700" width="60" height="13.300" fill="#ffce00"/>',
'it':'<rect width="60" height="40" fill="#fff"/><rect width="20" height="40" fill="#0f8f46"/><rect x="40" width="20" height="40" fill="#ce2b37"/>',
'fr':'<rect width="60" height="40" fill="#fff"/><rect width="20" height="40" fill="#1a3fa0"/><rect x="40" width="20" height="40" fill="#ef4135"/>',
'uk':'<rect width="60" height="40" fill="#012169"/><path d="M0 0L60 40M60 0L0 40" stroke="#fff" stroke-width="8"/><path d="M0 0L60 40M60 0L0 40" stroke="#c8102e" stroke-width="3"/><path d="M30 0V40M0 20H60" stroke="#fff" stroke-width="13"/><path d="M30 0V40M0 20H60" stroke="#c8102e" stroke-width="7.500"/>',
'us':''.join(f'<rect y="{i*40/13:.2f}" width="60" height="3.200" fill="{"#b22234" if i%2==0 else "#fff"}"/>' for i in range(13))+'<rect width="26" height="21.500" fill="#2b2f6b"/>'+''.join(f'<circle cx="{3+x*4+(y%2)*2}" cy="{2.6+y*4}" r=".9" fill="#fff"/>' for y in range(5) for x in range(6-(y%2)))}
LAND={**{k:'jp' for k in(960,1035,1117,1190,1268,1353,1427,1497,1563)},**{k:'uk' for k in(1649,1836,1899,1960,2091,2288)},**{k:'de' for k in(1711,1774,2028,2162,2227,2416)},**{k:'us' for k in(2481,2546,2610,2679,2749,2811,2883)},**{k:'it' for k in(2945,3073,3135)},**{k:'fr' for k in(3010,3198,3263,3326)}}
