#!/usr/bin/env python3
"""Polish names for the tuning parts of the data files (gt4_expansion.json), made by rule.

python3 -I scripts/polish/part_names.py <gt4_expansion.json>          rewrites the section of texts/polish.txt
python3 -I scripts/polish/part_names.py <gt4_expansion.json> --list   what the rules leave in English, and sentences without Polish

A maker keeps its name; the word for the part comes first and the maker after it: "HKZ Intercooler" -> "Intercooler HKZ".
"""
import collections, json, os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TEXTS, HEAD = ROOT + '/texts/polish.txt', '== names of parts, written by scripts/polish/part_names.py'
FIGURE = re.compile(r'(?<![A-Za-z\d])[+-]?\d+(?:[.,:]\d+)*')
shape = lambda s: FIGURE.sub('#', s)

# Whole names that no rule says well.
WHOLE = dict(l.split('|') for l in '''Stripped Interior|Goły środek
Bare Shell|Goła buda
Roll Cage|klatka
Stock Body|Seryjne nadwozie
Race Cams|Wyścigowe wałki
Race Camshafts|Wyścigowe wałki
Race Cam|Wyścigowy wałek
Fast Road Cams|Ostre wałki na ulicę
Fast Road Cam|Ostry wałek na ulicę
Big Cams|Ostre wałki
Big Cam|Ostry wałek
High Compression|wysoka kompresja
Bridge Port|Bridge port
Side Port Enlargement|Większe side porty
Full Straight Titanium System|Tytanowy przelot
Polished Intake|Polerowany dolot
Throttle|przepustnica
Empty Load Bay|Pusta paka
Bonnet Scoop Intercooler|Intercooler z chwytem na masce
Hammered Leaf Spring|Przeklepany resor
Shorter Leaf Springs|Krótsze resory
Frankenstein Turbo|Turbo Frankenstein
Stock Turbo Turned Up|Podkręcone seryjne turbo
High-Flow Stock Turbo|Seryjne turbo high-flow
Hybrid of the Stock Turbo|Hybryda seryjnego turbo
Budget Coilovers|Tanie coilovery
Two Clicks More|dwa kliki więcej
Second Hand|z drugiej ręki
Plug-in|na wtyczkę
Roof Rack|Bagażnik dachowy
Tow Ball|hak
No Spare|Bez zapasu
No Heater|bez ogrzewania
No Carpets|bez dywanów
Low Boost|mały boost
Turned Up|podkręcone
No Wastegate|bez wastegate'a
Bottom End|Dół silnika
Balanced Bottom End|Wyważony dół
Custom Tune|Własne strojenie
Adjustable AYC Controller|Regulowany sterownik AYC
ATTS Control Unit|Sterownik ATTS
EGR Delete|usunięty EGR
Swirl Flap Delete|usunięte klapki wirowe
Swirl Flap and EGR Delete|Usunięte klapki wirowe i EGR
EGR and Swirl Flap Delete|Usunięty EGR i klapki wirowe
Decat Pipe|Rura bez kata
Cold Air Feed|zimny dolot
Cold Air Box|cold air box
Clean Intake|czysty dolot
Boost-Up Kit|Zestaw boost-up
Parallel Twins|dwie turbiny naraz
Closed Deck|zamknięty blok
Lightened Stock Flywheel|Odchudzone seryjne koło zamachowe
Alloy Doors|Aluminiowe drzwi
Hood|maska
Trunk|klapa
Carbon Seats|Karbonowe fotele
Wings|błotniki
Nose|nos
Race Chassis Pack|Wyścigowy pakiet podwozia
Injection Pump Calibration|Kalibracja pompy wtryskowej
Lower Ride Height Correctors|Korektory niższej wysokości
Stiffer Spheres|Twardsze kule
Adjustable Links|regulowane łączniki
Activa Spheres|Kule z Activa
Anti-Roll|stabilizatory
Lowered Beam|Obniżona belka
Adjustable Beam|Regulowana belka
Quiet Pack|cichy tłumik
Stinger|stinger
Bored Block with Big Pistons|Rozwiercony blok z dużymi tłokami
Bored and Stroked Block|Blok po rozwiercie i ze stroker kitem
Big-Bore Sleeved Block|Tulejowany blok big bore
Full Race Exhaust|Pełny wydech wyścigowy
Full Custom Race Exhaust|Pełny wydech wyścigowy na zamówienie
Header to Tailpipe|Od kolektora po końcówkę
Triple Throttle Bodies|trzy przepustnice
Volumex Era Intercooler|Intercooler z epoki Volumexa
Works Race Suspension|Fabryczne zawieszenie wyścigowe
Works Race Flywheel|Fabryczne wyścigowe koło zamachowe
Works Close-Ratio #-Speed|Fabryczna krótka skrzynia, biegi: #
Lift Pump|pompa wstępna
Short Final Drive #/#|Krótkie przełożenie główne #/#
Autodelto Sliding Block Rear|Tylny most Autodelto z prowadnicą
Coilovers|coilovery
Tuning|strojenie
Uprated Side Intercooler|Większy boczny intercooler
Side Mount Upgrade Kit|Większe boczne intercoolery
Single-Mass Flywheel Kit|Koło jednomasowe
Option Dog Box|Kłowa skrzynia z opcji
Cat-Back Exhaust|wydech cat-back
DPF-Back Sport Exhaust|Sportowy wydech za DPF
Race Pads|Wyścigowe klocki
Linings|okładziny
Shoes|szczęki
Merged Race Header|Wyścigowy kolektor zbiorczy
Discs|Tarcze
Balance Valve|zawór balansu
Bias Valve|zawór balansu
Brake Bias Valve|Zawór balansu hamulców
Adjustable Brake Bias Kit|Regulacja balansu hamulców
Low Pressure Fuel Pump|pompa niskiego ciśnienia
High Pressure Fuel Pump|pompa wysokiego ciśnienia
Port Injection Kit|dodatkowe wtryski w dolocie
Bigger Injector|większy wtrysk
Bigger Throttle|większa przepustnica
Big Throttle|duża przepustnica
Bigger Nozzles|Większe końcówki
Race Nozzles|Wyścigowe końcówki
Dual CP3 Pump Kit|dwie pompy CP3
Twelve Forged Pistons|Dwanaście kutych tłoków
Rods|korby
Pistons|tłoki
Crank|Wał
Triple Mikuna # Side Drafts|Trzy boczne gaźniki Mikuna #
Bucket Seat|Kubeł
Plexiglass|pleksi
Polycarbonate|poliwęglan
Street Aero Body Kit|Pakiet aero na ulicę
Kafer Bar|Kafer bar
Stock ECU|Seryjne ECU
Velocity Stacks|Trąbki dolotowe
Airbox|airbox
Fiberglass and Lexan Kit|Włókno szklane i lexan
Forged N42 Pistons and Rods|Kute tłoki N42 i korby
Front Disc Conversion|Zamiana na tarcze z przodu
Tubular Manifold and Sports Cat|Rurowy kolektor i sportowy kat
Thick Head Gasket|gruba uszczelka
Adjustable ABS|regulowany ABS
Custom EcuFlash Map|mapa EcuFlash
Tephro Custom Code|soft Tephro
Organic Sport Clutch|Sportowe sprzęgło organiczne
Tarmac Race Suspension|Wyścigowe zawieszenie na asfalt
Full # Inch Turbo-Back|Wydech od turbo, # cali
Full # Inch System|Pełny wydech, # cali
Full # Inch Race System|Wydech wyścigowy, # cali
# Inch Exhaust System|Wydech # cali
Full #-# Race Exhaust|Pełny wydech wyścigowy #-#
Short Springs|krótkie sprężyny
Full Boost|pełny boost
K04 Turbo at Full Boost|K04 na pełnym booście
K03 Turbo at Full Boost|K03 na pełnym booście
Barrett T3 at Full Boost|Barrett T3 na pełnym booście
Borshch VE Pump Tuning|Strojenie pompy Borshch VE
Mechanical M-Pump Conversion|Zamiana na mechaniczną pompę M
Close-Ratio #rd and #th|Krótka trójka i czwórka
Rebuilt #B with #-Piece Seals|#B po remoncie, uszczelniacze #-częściowe
Rebuilt #A with #-Piece Seals|#A po remoncie, uszczelniacze #-częściowe
Clutch of the # HP TDI|Sprzęgło z TDI # HP
Turbo of the # HP TDI|Turbo z TDI # HP
Lockhead Four-Piston Brakes|Czterotłoczkowe hamulce Lockhead
AQ Four-Piston Brakes|Czterotłoczkowe hamulce AQ
Exedo Hyper Single|Sprzęgło jednotarczowe Exedo Hyper
Nismo Super Coppermix Twin|Sprzęgło dwutarczowe Nismo Super Coppermix
Tiltan Brake Bias Valve|Zawór balansu hamulców Tiltan
OS Gaken Superlock Custom|Szpera OS Gaken Superlock Custom
ZS Lamella Custom|Szpera ZS Lamella Custom
Cusko RS Custom|Szpera Cusko RS Custom
Nismo R180 Custom|Szpera Nismo R180 Custom
Grippar Custom|Szpera Grippar Custom
Quaffe ATB Front and Rear|Szpera Quaffe ATB, przód i tył
Twin Keihan Carbs from the D14A1|Dwa gaźniki Keihan z D14A1
Barrett T2 from the Bigger XUD|Barrett T2 z większego XUD
#J Gearbox from a TDI|Skrzynia #J z TDI
Close-Ratio Getrog Gear Set|Krótkie biegi Getrog
Tomeo Poncam|Wałki Tomeo Poncam
Tomeo Poncam #|Wałki Tomeo Poncam #
GT1749V with Billet Wheel|GT1749V z frezowanym wirnikiem
Barrett GT1546 from the HDi #|Barrett GT1546 z HDi #
Barrett GT2860RS on HKZ Manifold|Barrett GT2860RS na kolektorze HKZ'''.split('\n'))
# (what the segment ends with, what it is in Polish; {} is where the rest goes)
N = r'(?:Aluminium|Aluminum)'
RULES = [(re.compile(a + '$'), b) for a, b in [l.rsplit('|', 1) for l in '''Carbon Panels|{} Karbonowe panele
Lexan Windows|{} szyby z lexanu
Roll Cage|klatka {}
Safety Devises Cage|klatka Safety Devises
(?:Lexan|Fiberglass) Kit|{} zestaw lekkich części
Brake Bias Adjuster|Regulator balansu hamulców {}
Front Brake Calipers|Przednie zaciski {}
Rear Axle Damper|{}
Big Brake Kit|Big brake kit {}
Caliper Kit|Zaciski {}
Front Brakes|Przednie hamulce {}
Brake Upgrade|Większe hamulce {}
Brake Swap|Hamulce {}
Brake Conversion|Hamulce {}
Disc Brakes|Hamulce tarczowe {}
Disc Conversion|Zamiana na tarcze {}
ABS Kit|Zestaw ABS {}
Front Discs|przednie tarcze {}
Discs|tarcze {}
Rotors|tarcze {}
Brakes|Hamulce {}
Organic Clutch|Sprzęgło organiczne {}
Cerametallic Clutch|Sprzęgło ceramiczno-metalowe {}
Hyper Twin Clutch|Sprzęgło dwutarczowe {} Hyper
Carbon Twin Clutch|Karbonowe sprzęgło dwutarczowe {}
Carbon Triple Clutch|Karbonowe sprzęgło trzytarczowe {}
Twin-? ?Plate Clutch|Sprzęgło dwutarczowe {}
Twin-Disc (?:Race )?Clutch|Sprzęgło dwutarczowe {}
Triple-Plate Clutch|Sprzęgło trzytarczowe {}
Quad-Plate Clutch|Sprzęgło czterotarczowe {}
Carbon Single-Plate Clutch|Karbonowe sprzęgło jednotarczowe {}
Single-Plate Clutch|Sprzęgło jednotarczowe {}
Single Clutch|Sprzęgło jednotarczowe {}
Ultra-Light Clutch|Ultralekkie sprzęgło {}
(?:Sintered Paddle|Paddle|Six-Puck) Clutch|Sprzęgło łopatkowe {}
Sintered Clutch|Sprzęgło spiekowe {}
Sports? Clutch(?: Kit)?|Sportowe sprzęgło {}
Race(?: Engineering)? Clutch|Wyścigowe sprzęgło {}
Rally Clutch|Rajdowe sprzęgło {}
Street Disc Clutch|Sprzęgło na ulicę {}
Performance Clutch|Sprzęgło {} Performance
Clutch(?: Kit)?|Sprzęgło {}
Ultra-Light Flywheel|Ultralekkie koło zamachowe {}
Super-Light Flywheel|Superlekkie koło zamachowe {}
(?:Light|Lightweight|Lightened) Flywheel|Lekkie koło zamachowe {}
Lightweight (?:Aluminium|Aluminum) Flywheel|Lekkie aluminiowe koło zamachowe {}
(?:Billet )?(?:Aluminium|Aluminum) Flywheel|Aluminiowe koło zamachowe {}
Lightweight Steel Flywheel|Lekkie stalowe koło zamachowe {}
Single-Mass Steel Flywheel|Stalowe koło jednomasowe {}
(?:Billet )?Steel Flywheel|Stalowe koło zamachowe {}
Lightened Dual-Mass Flywheel|Lżejsza dwumasa {}
(?:Forged )?Chromoly Race Flywheel|Wyścigowe koło zamachowe chromoly {}
(?:Forged )?Chromoly Flywheel|Koło zamachowe chromoly {}
Race Flywheel|Wyścigowe koło zamachowe {}
Rally Flywheel|Rajdowe koło zamachowe {}
Racing Flywheel|Wyścigowe koło zamachowe {}
Balanced Flywheel|Wyważone koło zamachowe {}
Flywheel|Koło zamachowe {}
Straight-Cut Dog Gear Set|Kłowe biegi o prostych zębach {}
Dog Engagement(?: Gear)? (?:Kit|Set)|Kłowe biegi {}
Dog Gear Set|Kłowe biegi {}
Dogbox Kit|Kłowa skrzynia {}
Sequential Dog Box|Kłowa sekwencja {}
Dog Box|Kłowa skrzynia {}
Close-Ratio Dogleg Gear Set|Krótkie biegi dogleg {}
Close-Ratio Gear Set|Krótkie biegi {}
Close-Ratio Gears|Krótkie biegi {}
Close-Ratio Gearbox|Krótka skrzynia {}
Sequential Gearbox|Skrzynia sekwencyjna {}
#-Speed Sequential Gearbox|Skrzynia sekwencyjna, biegi: #
#-Speed Sequential|Skrzynia sekwencyjna {}, biegi: #
#-Speed Dogleg(?: Box)?|Skrzynia dogleg {}, biegi: #
#-Speed Dogbox Kit|Kłowa skrzynia {}, biegi: #
#-Speed Dog Box|Kłowa skrzynia {}, biegi: #
Close-Ratio #-Speed|Krótka skrzynia {}, biegi: #
#-Speed Servo Gearbox|Skrzynia Servo, biegi: #
#-Speed Gearbox|Skrzynia {}, biegi: #
#-Speed Swap|Swap skrzyni {}, biegi: #
#-Speed|Skrzynia {}, biegi: #
Gearbox Swap|Swap skrzyni {}
Strengthened Gearbox|Wzmocniona skrzynia {}
Gearbox|Skrzynia {}
One-Piece Carbon Driveshaft|Jednoczęściowy wał z karbonu {}
Carbon Driveshaft|Wał napędowy z karbonu {}
(?:Balanced Propeller Shaft)|Wyważony wał napędowy {}
Lightened Steel Propshaft|Lżejszy stalowy wał napędowy {}
Lightweight Prop Shaft|Lekki wał napędowy {}
Adjustable Plate Differentials?|Regulowana szpera płytkowa {}
#-Way Plate Differentials?|Szpera płytkowa #-Way {}
Plate Differential #-Way|Szpera płytkowa #-Way {}
#-Way Differential|Szpera {} #-Way
Helical Differential|Szpera śrubowa {}
Adjustable Differential|Regulowana szpera {}
ATB Differential|Szpera {} ATB
Torse?o?n Differential|Szpera Torson {}
Custom Differentials?|Szpera {} Custom
Rally Differential|Rajdowa szpera {}
Differentials?|Szpera {}
Carbon LSD(?: Set)?|Karbonowa szpera {}
Limited Slip Diff|Szpera {}
Limited Slip|Szpera {}
LSD|Szpera {}
GT LSD Pro|Szpera {} GT Pro
GT LSD #-Way|Szpera {} GT #-Way
#-Way|Szpera {} #-Way
Race Core Intercooler|Wyścigowy intercooler {}
Race Intercooler|Wyścigowy intercooler {}
Competition Intercooler|Intercooler {} Competition
Sports Intercooler|Sportowy intercooler {}
Side Mount Intercooler|Boczny intercooler {}
Uprated Side Mount Intercooler|Większy boczny intercooler {}
Front Mount Intercooler(?: Kit)?|Front mount {}
Front Mount Kit|Front mount {}
Big Core Front Mount|Front mount z dużym rdzeniem {}
Front Mount|Front mount {}
Top Mount|Top mount {}
V-Mount Kit|V-mount {}
Billet Manifold|Frezowany kolektor {}
Race Core|Wyścigowy intercooler {}
Intercooler Kit|Intercooler {}
Intercooler|Intercooler {}
Race Coilovers|Wyścigowe coilovery {}
Motorsport Coilovers|Coilovery {} Motorsport
Street Coilovers|Uliczne coilovery {}
Racing Coilovers|Wyścigowe coilovery {}
Coilovers|Coilovery {}
Lowering Springs|Krótsze sprężyny {}
Short Springs|krótkie sprężyny {}
Race Springs|wyścigowe sprężyny {}
Sport Springs|Sportowe sprężyny {}
Progressive Springs|Progresywne sprężyny {}
Rally Springs|Rajdowe sprężyny {}
Springs|Sprężyny {}
Adjustable Rally Dampers|Regulowane rajdowe amortyzatory {}
Dampers|amortyzatory {}
Bars|stabilizatory {}
Sway Bars|stabilizatory {}
Race Suspension|Wyścigowe zawieszenie {}
Rally Suspension|Rajdowe zawieszenie {}
Front Suspension|Przednie zawieszenie {}
Suspension|Zawieszenie {}
Adjustable Platforms|Regulowane {}
Forged Internals|Kute wnętrze {}
Forged Engine|Kuty silnik {}
Forged Big-Bore Piston Kit|Kute tłoki big bore {}
Big-Bore Piston Kit|Tłoki big bore {}
Forged Pistons|Kute tłoki {}
Forged Rods|kute korby {}
H-Beam Rods|korby H {}
I-Beam Rods|korby I {}
Steel Rods|stalowe korby {}
Rods|korby {}
Pistons|Tłoki {}
Rod Bolts|śruby korb {}
Studs|szpilki {}
Crank Stroker Kit|Stroker kit {}
Stroker Kit|Stroker kit {}
Stroker|Stroker {}
Closed Deck Short Block|Short block {}, zamknięty blok
Bottom End|Dół silnika {}
Steel Crank|Stalowy wał {}
Balanced Crank|Wyważony wał {}
Crank Conversion|Wał {}
Crank|Wał {}
Engine Management|ECU {}
Standalone ECU|ECU {}
Custom Code|{}, własny soft
Custom EcuFlash Map|własną mapą EcuFlash
Custom Tune|{}, własne strojenie
Remap|{}, nowa mapa
Flash|Mapa {}
ECU|ECU {}
Titanium Full System|Pełny wydech z tytanu {}
Ti Full System|Pełny wydech z tytanu {}
Titan Full System|Pełny wydech z tytanu {}
Full Titanium Race Exhaust|Tytanowy wydech wyścigowy {}
Race Full System|Pełny wydech wyścigowy {}
Full Race System|Pełny wydech wyścigowy {}
Full System|Pełny wydech {}
Full Rally Exhaust|Pełny wydech rajdowy {}
Titanium Silencer|Tytanowy tłumik {}
Sport Rear Silencers?|Sportowy tłumik końcowy {}
Straight-Through Rear Silencer|Przelotowy tłumik końcowy {}
Straight-Through Silencer|Tłumik przelotowy {}
Rear Silencer|Tłumik końcowy {}
Race Silencers|Wyścigowe tłumiki {}
Sports? Side Silencer|Sportowy tłumik boczny {}
Sports? Silencer|Sportowy tłumik {}
Silencers|tłumiki {}
Silencer|Tłumik {}
Twin-Pipe Exhaust|Wydech z dwiema rurami {}
Free-Flow Exhaust|Przelotowy wydech {}
Turbo-Back|Wydech od turbo {}
Cat-Back(?: Exhaust)?|Cat-back {}
Exhaust System|Wydech {}
Race Exhaust|Wyścigowy wydech {}
Exhaust|wydech {}
Inch System|Pełny wydech {} cali
Inch Race System|Wydech wyścigowy {} cali
Equal-Length Header|Kolektor równej długości {}
Tubular Headers|Rurowe kolektory {}
Tubular Manifold|rurowy kolektor {}
Race Headers|Wyścigowe kolektory {}
Headers|Kolektory {}
Header|Kolektor {}
Manifolds|Kolektory {}
Outlet Pipe|Outlet {}
Front Pipe|front pipe {}
Down-?[Pp]ipe|Downpipe {}
Decat Downpipe|Downpipe bez kata {}
Sport Cat Downpipe|Downpipe ze sportowym katem {}
Sports? Cats?|sportowy kat {}
Fast Road Cams?|Ostre wałki na ulicę {}
Fast Road Camshaft|Ostry wałek na ulicę {}
Reprofiled Diesel Camshaft|Przeszlifowany wałek do diesla {}
Reprofiled Camshafts|Przeszlifowane wałki {}
(?:Reprofiled|Reground) Camshaft|Przeszlifowany wałek {}
High-Lift Cams|Wałki o dużym wzniosie {}
Pro Cams|Wałki {} Pro
Race Cams|Wyścigowe wałki {}
Race Camshafts|Wyścigowe wałki {}
Race Cam|Wyścigowy wałek {}
Performance Camshafts|Wałki {} Performance
Sport PD Camshaft|Sportowy wałek PD {}
Sport Camshafts|Sportowe wałki {}
Sport Camshaft|Sportowy wałek {}
Sport Cam|sportowy wałek {}
Street Camshaft|Wałek na ulicę {}
Uprated MultiAir Camshaft|Ostrzejszy wałek MultiAir {}
Rally Cams?|rajdowe wałki {}
Street Cam|wałek na ulicę {}
Cam Gears|regulowane koła {}
Camshafts|Wałki {}
Camshaft|Wałek {}
Cams|Wałki {}
Cam|wałek {}
Race Valve Springs|wyścigowe sprężyny zaworowe {}
Valve Springs|sprężyny zaworowe {}
V-CAM System|System {} V-CAM
Ported Cylinder Head|Portowana głowica {}
Ported Intake|portowany dolot {}
Intake Manifold|Kolektor ssący {}
Intake Bridge|Kolektor ssący {}
Six-Throttle Intake|Dolot z sześcioma przepustnicami {}
Six-Throttle Race Setup|Sześć przepustnic wyścigowych {}
Throttle Body Kit|Zestaw przepustnic {}
Four Throttle Bodies|Cztery przepustnice {}
Two Throttle Bodies|dwie przepustnice {}
Four Throttles|cztery przepustnice {}
Six Throttles|Sześć przepustnic {}
Throttle Bodies|Przepustnice {}
Slide Throttles|Przepustnice suwakowe {}
Cold Air Intake|Zimny dolot {}
Induction Kit|Dolot {}
Carbon Airbox|Karbonowy airbox {}
Style Airbox|Airbox w stylu {}
Race Intake|Wyścigowy dolot {}
Intake|dolot {}
Cone Filter|Filtr stożkowy {}
Open Filter|Otwarty filtr {}
Panel Filter|Filtr panelowy {}
Filters|filtry {}
Twin Turbo Conversion|Przeróbka na twin turbo {}
Turbo Conversion|Turbo {}
Single Turbo|Single turbo {}
Turbo Upgrade|Większe turbo {}
Turbo Kit|Turbo kit {}
Low Boost Kit|Kit {}, mały boost
Budget Kit|Tani kit {}
Twin-Scroll Kit|Kit twin-scroll {}
Race Kit|Kit wyścigowy {}
Hybrid Turbo(?: Kit)?|Hybrydowe turbo {}
Hybrid|Hybryda {}
Bolt-On Turbo|Turbo {} bez przeróbek
Ball Bearing Turbo|Turbo {} na łożyskach kulkowych
Turbo Parts|Części turbo {}
Turbo|Turbo {}
Twins|Twin turbo {}
Turbo Prototype Kit|Prototypowy kit turbo {}
Engine Parts|Części silnika {}
Race Engine Kit|Wyścigowy silnik {}
Two-Port Head|Głowica {} z dwoma kanałami
Bolt-On Kit|Kit {} bez przeróbek
(?<!-)Kit|Kit {}
Race Injectors #%|Wyścigowe wtryski {} #%
cc Injectors|wtryski {} cc
lb Injectors|wtryski {} lb
HP Injectors|wtryski {} HP
Injectors|wtryski {}
Injection Pump|pompa wtryskowa {}
Pump Head|głowica pompy {}
Lift Pump|pompa wstępna {}
Pumps|pompy {}
Pump|Pompa {}
Nozzles|Końcówki {}
Coil Packs?|cewki {}
Single Coil|cewka {}
Recurved Distributor|Aparat zapłonowy po przeróbce {}
Distributor|Aparat zapłonowy {}
Body Kit|Pakiet {}
Race Pads|Wyścigowe klocki {}
Sport Pads|Sportowe klocki {}
Pads|Klocki {}
Shoes|szczęki {}
bar|{} bar
Head Gasket|uszczelka pod głowicą {}
Liners|tuleje {}
Block|Blok {}'''.split('\n')]]
GLUE = {' and ': ' i ', ', ': ', ', ' with ': ' + ', ' on ': ' na ', ' from the ': ' z ', ' of the ': ' z '}

def one(s):
    """A segment without joining words."""
    if s in WHOLE: return WHOLE[s]
    m = re.fullmatch(r'Ported (.*?) ?(Cylinder Heads?|Heads?)', s)
    if m: return ('Portowane głowice ' if m[2].endswith('s') else 'Portowana głowica ') + m[1]
    m = re.fullmatch(r'Twin (W[ae]ber)s?(.*)', s)
    if m: return 'Dwa gaźniki ' + m[1] + m[2]
    m = re.fullmatch(r'Twin (Solax|Solax|Mikuna|Mikuno) (.*)', s)
    if m: return f'Dwa gaźniki {m[1]} {m[2]}'
    if re.match(r'Forged [MNSB]\d\d', s): return re.sub(r'^Forged (\S+).*', r'Kute \1', s)
    best = None
    for rule, polish in RULES:
        m = rule.search(s)
        if m and (m.start() == 0 or s[m.start() - 1] in ' -') and (best is None or m.start() < best[0]): best = (m.start(), polish)
    if not best: return None
    rest = s[:best[0]].strip()
    for a, b in (('Uprated', 'Wzmocnione'), ('Full', 'Pełny'), ('Bare Shell', 'Goła buda')):
        if rest == a: rest = ''
    said = re.sub(r'\s+', ' ', best[1].replace('{}', rest)).strip().replace(' ,', ',').replace('Four-Piston', 'czterotłoczkowe').replace(' Inch', ' cali')
    return said

def name(s):
    if s in WHOLE: return WHOLE[s]
    if (whole := one(s)) and not re.search(r' and |, | with | on | from the | of the ', s): return whole[0].upper() + whole[1:]
    pieces = re.split(r'( and |, | with | on | from the | of the )', s)
    if len(pieces) == 1: return None
    out, any_ = [], False
    for i, p in enumerate(pieces):
        if i % 2: out.append(GLUE[p]); continue
        said = one(p)
        if said is None: said = p
        else: any_ = True
        if i: said = said[0].lower() + said[1:] if said.split()[0] in LOWER else said
        out.append(said)
    return (lambda t: t[0].upper() + t[1:])(''.join(out)) if any_ else None
LOWER = {w for l in list(WHOLE.values()) + [b for _, b in RULES] for w in l.split()[:1]}
LOWER -= {'Turbo', 'ECU', '{}'}
LOWER |= {'Turbo'}

def main():
    data = json.load(open(sys.argv[1]))
    names = collections.Counter(shape(p['name']) for p in data['parts'])
    done = {n: name(n) for n in names}
    done = {n: p for n, p in done.items() if p and p != n and re.sub('[^#]', '', n) == re.sub('[^#]', '', p)}
    text = open(TEXTS, encoding='utf8').read()
    before, _, after = text.partition(HEAD)
    after = after[after.index('\n== '):] if '\n== ' in after else ''
    if '--list' in sys.argv:
        for n in names:
            if n not in done: print('name    ', n)
        known = {l for l in text.split('\n') if l and l[0] != ' '}
        seen = collections.Counter(shape(s) for p in data['parts'] for s in re.split(r'(?<=[.!?]) ', p.get('text', '')) if s)
        for s in seen:
            if s not in known: print('sentence', s)
        return
    mine = {l for l in (before + after).split('\n') if l and l[0] != ' '}
    body = ''.join(f'{n}\n  {p}\n' for n, p in sorted(done.items()) if n not in mine)
    open(TEXTS, 'w', encoding='utf8').write(before.rstrip('\n') + '\n\n' + HEAD + '\n' + body + after)
    print(len(done), 'names of', len(names))
if __name__ == '__main__': main()
