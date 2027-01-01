#pragma once
// What the garage people say: the dyno tuner, the Workshop's mechanic and the MOT tester. Words only, nothing here changes a car.
// ONE FILE FOR ALL OF IT: to add a line, write it into its list (up to kMostLines) and build. Plain ASCII; about 125 characters at most, the tests
// check that. Brands are parodies: Carliing, Gregggs, Halfrauds, Red Bulll, WD-41.
#include <cstddef>

namespace gt2::words {
constexpr int kMostLines = 16;
struct Say { const char* lines[kMostLines]; };
constexpr int Count(const Say& s) { int n = 0; while (n < kMostLines && s.lines[n]) n++; return n; }

// Picks a line, never the one this list gave last time. `dice` is any number.
inline const char* Pick(const Say& s, unsigned dice) {
    static const Say* lists[192];
    static int last[192];
    const int n = Count(s);
    if (!n) return "";
    int slot = 0;
    while (slot < 191 && lists[slot] && lists[slot] != &s) slot++;
    if (lists[slot] != &s) lists[slot] = &s, last[slot] = -1;
    int k = int(dice % unsigned(n));
    if (k == last[slot]) k = (k + 1) % n;
    return s.lines[last[slot] = k];
}

// ---------------------------------------------------------------- THE MOT TESTER, after a backyard mod went on. In the order of backyard::Mod.
constexpr int kMotLists = 27;
inline constexpr Say kMot[kMotLists] = {
    /* resistor       */ {{"One resistor, 3 cents. Best power per penny I have seen all year.", "The ECU thinks it is August. It is February. In Hull.", "Advisory: engine lives in a fantasy world. So does the owner.", "Found a resistor. Could not resist.", "Fuel temperature reads 'Benidorm'."}},
    /* fuel screw     */ {{"Smoke test: could not find the car afterwards.", "Followed it in with fog lights on.", "Paint mark on the pump has moved. The owner says 'the wind'.", "Passed the smoke test. The building did not.", "Three pigeons have made a complaint."}},
    /* timing         */ {{"Timing set by ear. Owner is a bit deaf.", "Ignition timing: jazz.", "Asked for the timing figures. He whistled them.", "Distributor held in place by optimism.", "It idles like it has just remembered something."}},
    /* aquarium valve */ {{"Boost control by pet shop. New one on me.", "Found a fish tank valve. No fish. Asked no questions.", "Advisory: change 20% of the water every week.", "Boost reads 'one guppy over standard'.", "Somewhere a goldfish is holding its breath."}},
    /* boost screw    */ {{"One more turn, he said. They all say that.", "Boost gauge now points at the glovebox.", "The turbo made eye contact. It wants help.", "Screw is marked MORE and VERY MORE.", "Advisory: keep a dustpan handy for the turbo."}},
    /* flipped lid    */ {{"Air cleaner fitted upside down. Owner fitted the right way up, we think.", "Goes WOOO. Not a test item.", "Asked why the lid is upside down. He said 'WOOO'.", "0 hp gained. 1 grin measured.", "Air filter lid: Australian specification."}},
    /* drilled airbox */ {{"Airbox has more holes than the owner's story.", "Intake now filters birds and larger.", "Found half a leaf, two wasps and a crisp.", "Air filter is on holiday. So is common sense.", "Drilled for lightness. Saved four grams."}},
    /* cut silencer   */ {{"Silencer missing. So is my hearing.", "Noise test: WHAT?", "Exhaust system: brief.", "The kettle in the office fell off the shelf.", "Neighbours have signed a card. It is not a nice card."}},
    /* cut springs    */ {{"Ground clearance: one Gregggs sausage roll.", "Suspension test: my back failed.", "Could not get the jack under it. Or a sheet of paper.", "Springs cut with a grinder and a clear conscience.", "Drove over a coin. Heads.", "Speed bump outside has filed a claim."}},
    /* bare interior  */ {{"Rear seats missing. Owner says 'race car'. It has a tax disc for a caravan.", "Interior: echo.", "Found a tent peg where the seat used to be.", "Weight saved: 30 kg. Friends lost: three.", "No spare wheel. Has a phone number for his dad."}},
    /* friend's map   */ {{"Mapped by a man called Daz. Say no more.", "ECU software signed 'xX_DAZ_Xx'.", "Map file is called final_FINAL_v3_real.bin.", "Asked for the dyno sheet. Got a thumbs up emoji.", "Pulls like a train. A replacement bus, in fact.", "Stage 1 of what, nobody could tell me."}},
    /* drilled discs  */ {{"Holes drilled by hand. Possibly by foot.", "Discs could be used to strain pasta.", "Pattern of the holes: weather map of Scotland.", "Drilled discs. Also drilled one tyre, by the look of it.", "Counted 14 holes. Owner remembers 12."}},
    /* EGR blank      */ {{"EGR valve closed by Carliing. Best use of it so far.", "Found beer in the engine bay. Empty. Pity.", "Gasket has a best before date.", "Emissions kit sponsored by the off-licence.", "Exhaust gas recirculation: called time at the bar."}},
    /* gutted cat     */ {{"Emissions test: the machine has asked to go home.", "Shook the catalyst. It answered.", "Cat is empty. No milk could help it.", "My eyes watered. I am not an emotional man.", "Smells like 1974. My favourite year, but still."}},
    /* welded diff    */ {{"Dad's welding: 10/10 for effort. Advisory: hide the welder.", "It hopped into the bay like a rabbit.", "Differential: no differential.", "Three-point turn took eleven points.", "Weld looks like chewing gum. Checked. Some of it is.", "Left two black lines in my car park. Lovely ones."}},
    /* fan switch     */ {{"Switch labelled 'FAN OR EJECT'. Did not test.", "Bedside lamp switch on the dash. Very cosy.", "Fan always on. Lost my hat.", "Pressed the switch. The radio stopped. The wipers clapped.", "Wiring by the owner. Fire extinguisher by me."}},
    /* bricks         */ {{"Advisory: boot contains a small wall.", "Boot is up for planning permission.", "Forty kilos of bricks. Good bricks, mind.", "Rear axle load: semi-detached.", "He offered me a brick to pass it. Kept the brick."}},
    /* cherry bomb    */ {{"Heard you arrive. From Leicester.", "Set off four car alarms and one vicar.", "Exhaust is the size of a bean tin and twice as musical.", "Noise test passed. The meter is broken now, so it counts.", "Even the pigeons have moved out."}},
    /* cone filter    */ {{"Adds 0 hp and 40 hp of confidence.", "Filter is hot, shiny and useless. Like my ex-boss.", "Induction noise good. Induction less so.", "It breathes its own engine heat. Like a sauna with a number plate.", "Chrome came off on my finger. Finger looks faster."}},
    /* tuning box     */ {{"Opened the tuning box. One resistor and a lot of glue.", "Box says 'STAGE 2 PRO'. Weighs less than its sticker.", "Plug and play. Mostly play.", "Injectors have asked for a union rep.", "Warranty card is in crayon."}},
    /* fake blow-off  */ {{"Turbo noise: yes. Turbo: no.", "Blow-off valve runs on two AA batteries.", "Went PSSSHT in the bay. The dog has left home.", "No turbo found. Looked twice. He seemed so sure.", "Volume knob on the turbo. That is new."}},
    /* fuel magnets   */ {{"Magnets on the fuel line. Took my spanner. Want it back.", "Fuel molecules now stand in an orderly queue. Very British.", "Best thing on this car, if you own a fridge.", "Fuel saved: none. Paper clips collected: nine.", "The magnets work. They have found all the rust."}},
    /* sticker        */ {{"+5 hp sticker fitted. Now needs +5 brakes.", "Sticker is holding the boot together. Do not remove.", "Fastest sticker in the car park.", "Spelled 'RACNIG'. Bold.", "Counted the stickers. It should do 400 hp by now."}},
    /* nitro obd2     */ {{"Plugged in a box with four LEDs. It is learning. Bless it.", "Power up 35% on the leaflet, 0% on the planet.", "It blinks in Morse. It says 'refund'.", "Contents: lights. Purpose: also lights.", "It drains the battery. So it does do something."}},
    /* electric turbo */ {{"Electric turbo fitted. My hairdryer makes more boost.", "Goes Bzzzz. So does my toothbrush.", "JDM RACING. Made by someone who has never seen a car.", "Checked boost. Got a light breeze.", "+30 HP UNIVERSAL. Universe not included."}},
    /* caliper covers */ {{"Caliper covers say BRENBO. Nearly.", "Big red brakes. Plastic. Ask the wall.", "One fell off while I was looking at it. I felt bad.", "Stops in 40 metres. Looks like it stops in 20.", "Cable ties torqued to spec."}},
    /* part worn      */ {{"Four tyres, four makes, one funeral.", "Tyres are old enough to vote.", "Tread depth: memory.", "Date code is in Roman numerals.", "They are round. That is my whole report.", "Rubber so hard I wrote my name on the road with it."}},
};

// ---------------------------------------------------------------- THE WORKSHOP
enum Job : int { kJobOil, kJobClutch, kJobTurbo, kJobEngine, kJobCoils, kJobInjectors, kJobJets, kJobScanner, kJobTyres, kJobPads, kJobDiscs,
                 kJobGearbox, kJobDiff, kJobShaft, kJobDampers, kJobExhaust, kJobCooler, kJobPump, kJobPlugs, kJobGlow, kJobs };
struct JobWords {
    const char* text; // what the part does and what wears it: true, and kept short
    Say fine, worn, done; // the mechanic: nothing wrong, worn or broken, just repaired
};
inline constexpr JobWords kWorkshop[kJobs] = {
    /* oil */ {"Fresh oil every 200 km of racing, sooner with a turbo. Old oil wears the engine and turbo fast. It is not a wine.",
        {{"Clean enough to fry chips in. Please don't.", "Lovely colour, that. Like a good pint.", "Dipstick is happy. The one in the engine, I mean.", "Nothing to do here. I will still suck my teeth, it's tradition."}},
        {{"That is not oil. That is a road.", "I have seen gravy with more go in it.", "When was this last changed? Which king was it?", "It came out in one piece. I named it Trevor.", "Smells like a chip shop fire. Change it."}},
        {{"New oil in. The old lot has gone to live on a farm.", "Done. The engine said 'ahhh'.", "Fresh as a daisy. A slippery one.", "Changed. I only spilled it on the good floor."}}},
    /* clutch */ {"It slips when it is worn, or when the power is above its limit. Launches and big torque eat it for breakfast.",
        {{"Bites like my nan's terrier.", "Plenty of meat left on that.", "Good clutch. Who drives this, a vicar?", "All fine. Stop doing launches outside Gregggs and it stays fine."}},
        {{"I can smell it from here. I was at lunch.", "It slips more than a cat on lino.", "Revs go up, car stays put. That's not a gearbox, that's a hobby.", "You rest your foot on it, don't you. Don't lie.", "There is more clutch on my shoes than in the car."}},
        {{"Fitted. Now be gentle for five minutes. Four?", "New bite. Mind your neck.", "Gearbox out, gearbox in, two teas. Sorted.", "Done. The old plate is now a lovely ashtray."}}},
    /* turbo */ {"A worn one spools late and loses boost, a dead one makes none. Antilag, hot exhaust gas and old oil kill it.",
        {{"Spins like a dream. No play. I checked with my best finger.", "Healthy turbo. Let it cool down now and then, eh?", "That whistle is a good whistle.", "Nothing wrong. Go and annoy a hatchback."}},
        {{"Shaft wobbles more than me on a Friday.", "That is not a whistle. That is a cry for help.", "It makes less boost than a sneeze.", "Antilag, was it? Thought so. It always is.", "Found half the compressor wheel. Other half is in Belgium."}},
        {{"Fresh snail fitted. Feed it clean oil.", "Done. It goes stu-stu-stu again. I may have cried.", "Boost is back. So is your fuel bill.", "All new. The old one makes a nice doorstop."}}},
    /* engine */ {"Knock, a lean mixture and big boost on stock rods wear it out. It cannot be fixed with a louder radio.",
        {{"Sweet as a nut. Do not touch anything.", "Compression is lovely. I had to sit down.", "Strong engine. Whoever built it had no Daz near it.", "Runs like a sewing machine. A quick one."}},
        {{"That knocking is not the postman.", "It has more blow-by than a brass band.", "I listened to it. We both went quiet.", "Good news: the ashtray is fine.", "It burns oil, petrol and money, in that order.", "One cylinder has handed in its notice."}},
        {{"It lives! Stand back, just in case.", "Rings, bearings, gaskets, tears. All done.", "Two bolts left over. Joking. Probably.", "Good engine again. Tell Daz to keep his laptop shut."}}},
    /* coils */ {"Old coils burn out all of a sudden, and the ECU goes into limp mode. Boost wears them faster. They never call first.",
        {{"Big fat sparks. I know, I touched one.", "All coils present and shouting.", "Good spark. My hair used to be flat.", "Nothing wrong here. Next!"}},
        {{"Three cylinders are working. One is on strike.", "Limp mode? This is more of a lie-down.", "The coil has the colour of burnt toast. Smell too.", "It misses more than I miss 1996.", "Check Engine lamp works, at least. Very bright."}},
        {{"New coils. All cylinders are back from the pub.", "Done. Got a shock, said a word, got another.", "Sparks for everybody.", "Fitted. It fires on every single one now. Fancy."}}},
    /* injectors */ {"Clogged ones make the mixture lean. That costs power and hurts the engine. Magnets do not help. We asked.",
        {{"Spray pattern like a posh shower.", "Clean as a whistle. The good kind.", "They are fine. Buy it decent fuel once a year, for its birthday.", "Lovely mist. Very Lake District."}},
        {{"One sprays, one dribbles, one just thinks about it.", "Found supermarket fuel. And a bit of the supermarket.", "Clogged up like the M25 on a Friday.", "They spray like my uncle talks. In all directions.", "I've seen garden hoses with more finesse."}},
        {{"Flowing like Carliing on a bank holiday.", "Done. The mixture is right, the biscuits are gone.", "Every cylinder gets the same now. Proper socialism.", "Sorted. It drinks nicely, with its little finger out."}}},
    /* jets */ {"Dirty jets make the mixture lean. That costs power and hurts the engine. Old school problem, old school cure.",
        {{"Carburettors in tune. They sing, I weep.", "Clean jets. No laptop needed. Beautiful.", "Balanced by ear and by a biscuit.", "Nothing to do. I just like looking at them."}},
        {{"Found a spider in the main jet. He pays rent.", "It is running on fumes and stubbornness.", "This carb was last cleaned by a man with a moustache. In 1983.", "It spits, it coughs, it needs a hanky.", "Blocked. I blew in it. Now I taste of 4 star."}},
        {{"Jets are clean. The spider has a new flat.", "Done with a wire, a blow and a swear.", "It idles like a pocket watch. A cheap one, but still.", "Purring. Give it a bit of choke and a compliment."}}},
    /* scanner */ {"Reads and clears the fault codes. After a dead part is replaced, limp mode ends only when its code is cleared.",
        {{"No codes. I plugged it in twice, it's my only gadget.", "Computer says yes.", "All clear. The ECU is a bit bored.", "Nothing stored but good memories."}},
        {{"It printed a code, then a sigh.", "The ECU has written a letter. It's about you.", "Lamp is on for a reason. Black tape is not a repair.", "One code. In my day the car just caught fire."}},
        {{"Cleared. We never speak of it again.", "Gone. The ECU forgives, but it remembers.", "Lamp off. Take the tape off the dash now.", "Turned it off and on again. That'll be an invoice."}}},
    /* tyres */ {"Every race takes some tread, the driven wheels more. Down to 30% you hardly feel it, then the grip goes fast.",
        {{"Proper tread. You could lose a coin in there.", "Four good boots. All from the same decade.", "Black, round, grippy. No notes.", "They still have the little hairs on."}},
        {{"I can read the newspaper through these.", "Slicks, are they? No? Oh dear.", "I've seen more grip on a wet bar of soap.", "Balder than me. And I work here.", "One of these is mostly air. The rest is hope."}},
        {{"New rubber. The first roundabout is on me.", "Four matching tyres. People will think you're rich.", "Fitted and balanced. I kept the hairs.", "Done. Try to keep some of it off the road this time."}}},
    /* pads */ {"Thin pads brake less and fade sooner when they are hot. Without pads the discs go too. Then the hedge.",
        {{"Loads left. Stops like a tax inspector.", "Pads are fat and happy.", "It stops. I like that in a car.", "Fine. You could brake later, you know. You coward."}},
        {{"These pads are now a rumour.", "That grinding is the sound of money.", "I've seen thicker crisps.", "Stopping is optional, is it?", "The pads are gone. The hedge is next."}},
        {{"New pads, front and rear. Your passenger can breathe out.", "Done. It stops before the lights now, not after.", "Bed them in gently. Or on the way home, like everybody.", "Fitted. No more shouting 'brake!' at the brake."}}},
    /* discs */ {"Heat warps them, and then the brakes judder. Turning them is cheap, but only while they are thick enough.",
        {{"Flat as a pancake. A flat one.", "Shiny enough to shave in.", "Straight and true. Unlike the advert for this car.", "Good discs. No extra holes, I see. Well done."}},
        {{"It shakes so much my tea went frothy.", "Warped like a festival LP.", "These judder like a cheap washing machine.", "There is a lip on that you could keep a pint on.", "Brake at 100 and the radio changes station."}},
        {{"Smooth again. Both of you.", "Straight discs. Your fillings are safe.", "Done. The steering wheel no longer applauds.", "Turned out nice. That's a machining joke."}}},
    /* gearbox */ {"Big power wears the gears. A worn box grinds, and every shift takes longer. So does the bill.",
        {{"Snick, snick, snick. Lovely.", "All gears present. Even reverse.", "Shifts like butter. The spreadable one.", "Good box. You use the clutch, I can tell. Rare."}},
        {{"Third gear is now a suggestion.", "I drained the oil. It jingled.", "It changes gear like I change my mind.", "You have five gears. Well, you had.", "That crunch was not the crisps."}},
        {{"Rebuilt with patience, grease and a hammer.", "Every gear works. I tried them all, in your street.", "Done. Second gear says hello.", "No more crunch. Crunch is for biscuits."}}},
    /* diff */ {"Worn plates no longer lock: the inside wheel spins and the power is wasted. It looks good, it goes slow.",
        {{"Locks lovely. Both wheels are friends.", "Good diff. Nobody has welded it. I'm proud of you.", "Plates are fine. Go and find a roundabout.", "Nothing wrong with it. Nice and quiet."}},
        {{"One wheel does all the work. Like in this garage.", "Limited slip? Unlimited, more like.", "It's an open diff with a posh name now.", "The plates are thinner than a hotel sandwich.", "It whines. It must have heard the price."}},
        {{"Both wheels are back on speaking terms.", "Done. And no welder was harmed.", "New plates. The inside wheel has stopped showing off.", "It hooks up now. Mind the lamp posts."}}},
    /* shaft */ {"A worn joint makes the car vibrate at high speed. It is not a massage seat. You paid nothing for that.",
        {{"Straight as an arrow. Smooth as my chat.", "No play, no clonk. No joke either, sorry.", "Spins true. I watched it. Slow day.", "All good down there."}},
        {{"It clonks. I clonked back. We have an understanding.", "Above 100 it doubles as a paint mixer.", "It vibrates so much your sticker fell off.", "The joint is loose. I know the feeling.", "Your mirrors show three of everything."}},
        {{"Clonk removed. I kept it in a jar.", "Balanced. You can hold a coffee now. Don't.", "Done. Your mirrors show just one police car.", "Smooth again. Your teeth say thanks."}}},
    /* dampers */ {"Worn dampers cannot hold the springs. The car hops over bumps and floats. Fun on a boat, less so in a chicane.",
        {{"Push it down, it comes up once. Perfect.", "Firm but fair. Like my old headmaster.", "No leaks, no bounce.", "It corners flat. My sandwich stayed on the dash."}},
        {{"Pushed the wing down on Monday. It is still going.", "It's less a car, more a bouncy castle.", "Leaking. The dampers, not me. I'm just sweating.", "I felt seasick and it was parked.", "Speed bumps now come in threes."}},
        {{"Bounce is gone. The kids are gutted.", "New dampers. It has stopped nodding at people.", "Done. It sits down when it's told to.", "Stiff again. Mind the coffee and the kidneys."}}},
    /* exhaust */ {"Rust and heat open the joints. A leaking exhaust costs power and makes friends with nobody.",
        {{"Solid. I hit it with a spanner. I like doing that.", "No holes but the one you need.", "Sounds good, that. Rev it again. Again.", "Tight as my boss."}},
        {{"There's more hole than pipe.", "It's held on by rust, and the rust is tired.", "Somebody mended it with a bean tin. Good beans, too.", "It blows more than a referee.", "I sealed it with chewing gum. The gum left."}},
        {{"Gas-tight. You can hear the radio. Sorry about that.", "New joints. The bean tin is in the boot.", "Done. It growls now, it used to gargle.", "All sealed. Your neighbour sent a cake."}}},
    /* intercooler */ {"Old hoses and a cracked core let the boost out. A diesel then smokes black. That air was paid for.",
        {{"Holds pressure. So do I, till Friday.", "No leaks. Not even a small psst.", "Clean core, tight hoses. Somebody loves this car.", "Cold air in, big grin out."}},
        {{"Half your boost is outside. I can feel it. It's nice.", "The hose has a split. Someone used a sock. A sock!", "Psssss. That's not the blow-off, mate.", "The core has more leaks than a cabinet meeting.", "There's half a hedge in the intercooler."}},
        {{"All the boost now goes in the engine. Radical.", "New hoses. You can have your sock back.", "Done. The hiss is gone. I miss it.", "Tight. The hedge has been replanted."}}},
    /* fuel pump */ {"A weak pump runs short of fuel at high revs and full throttle. That is exactly where you live.",
        {{"Hums a nice tune. Fuel gets there on time.", "Good pressure. Better than my shower.", "Strong pump. Thirsty car. Rich fuel station.", "Nothing wrong. Carry on burning it."}},
        {{"It pumps like I run for the bus.", "Up top it's running on fumes and prayer.", "That whine is the pump. The other whine is you.", "It gives up at 6000. I give up at four o'clock.", "Weak as a motorway coffee."}},
        {{"New pump. It drinks like a stag do now.", "Fuel all the way to the red line. Go on, then.", "Done. No more coughing on the straight.", "Pressure is up. So is mine, I need a sit down."}}},
    /* spark plugs */ {"Cheap, and worth doing often. Worn plugs misfire under load. The best money you'll spend here.",
        {{"Nice tan on those. Like two weeks in Spain.", "Right gap, right colour. Textbook. I own the textbook.", "Good plugs. Leave them be.", "All sparking, no moaning."}},
        {{"The gap is so wide I could park in it.", "Black, wet and sad. The plugs, that is.", "It misfires in Morse. It says 'plugs'.", "These came with the car. The car came with a tape deck.", "I'd not light a barbecue with these."}},
        {{"New plugs. Cheapest smile in the shop.", "Done. One was cross-threaded. It wasn't me. Today.", "Every cylinder has its own candle again.", "Crisp. Rev it. Not now, the boss is asleep."}}},
    /* glow plugs */ {"They heat a cold diesel. Without them it is weak until it has warmed up. Much like you before coffee.",
        {{"Glowing nicely. Romantic, almost.", "Starts first time, even in Aberdeen.", "Warm hearts, all of them.", "The little orange light goes out. Job's a good 'un."}},
        {{"Cold start took ten minutes and all my language.", "One glows. The rest are just plugs.", "White smoke, shaking, swearing. And that was me.", "It wakes up like a teenager.", "I've had warmer handshakes from the tax man."}},
        {{"Glow restored. You can tell your diesel you love it.", "Starts like a petrol now. Don't tell it I said that.", "Done. No more blowing on it.", "Warm in seconds. Better than my flat."}}},
};
// Any part from 60 to 80%: used, but far from dead.
inline constexpr Say kWorkshopUsed = {{"Used, but it has a few races left in it. So have I.", "Not new, not dead. Middle aged, I'd call it.", "Seen better days. Seen worse ones too.", "It'll do for now. Those are the three saddest words in this trade.", "Worn a bit. The tuner on the dyno will moan about it.", "I wouldn't frame it, but I wouldn't bin it.", "It works. Don't make eye contact with it.", "Past its best. Who isn't?", "Fine for the shops. For a race, have a think.", "That's honest wear. The advert wasn't."}};
inline constexpr Say kWorkshopBroke = {{"Not enough money. The tea is free, though.", "Not enough money. I don't take coupons, or fish.", "Not enough money. Win a race, I'll wait.", "Not enough money. Is that a button? And a mint?", "Not enough money. The boss says no. The boss is me.", "Not enough money. I can fix half of it. No? Fair."}};

// ---------------------------------------------------------------- THE DYNO'S HIRED TUNER
// On a backyard mod that works, in the order of backyard::Mod (the ones that do nothing at all, he does not even see).
constexpr int kTunerMods = 21;
inline constexpr Say kTunerMod[kTunerMods] = {
    /* resistor       */ {{"There is a 3 cent resistor in your loom. I had to map around a lie.", "Your ECU thinks it is summer. I did not have the heart to tell it.", "I found the resistor. I am not angry, just disappointed."}},
    /* fuel screw     */ {{"You turned the pump screw. I opened the door. Then the other door.", "My lungs have filed for compensation.", "Somebody has been at that pump with a butter knife."}},
    /* timing         */ {{"Timing by ear? Which ear? The one with the hat on it?", "I set the distributor back. Leave. It. Alone.", "This distributor was pointing at the moon."}},
    /* aquarium valve */ {{"There is a fish tank valve on your wastegate. A FISH TANK VALVE.", "I tuned a turbo for eleven years. Never needed a pet shop.", "Give the fish its valve back, you animal."}},
    /* boost screw    */ {{"You lied to the ECU with a screw. The ECU told me everything.", "One more turn and the turbo is in my office ceiling.", "That screw cost ten dollars. The engine costs a bit more, mate."}},
    /* flipped lid    */ {{"Your air cleaner is upside down. So was your day, I assume.", "WOOO, it goes. Zero horsepower, it gives.", "I turned the lid round. It looked sad. I turned it back."}},
    /* drilled airbox */ {{"You drilled the airbox. The dust says thank you.", "Found sand in the intake. Been to Skegness?", "It is an airbox, not a cheese."}},
    /* cut silencer   */ {{"I wear ear defenders. I wore two pairs.", "Where is the silencer? No, really. Where?", "The fire brigade rang. I told them it was you."}},
    /* cut springs    */ {{"I needed a shovel to get your car on the rollers.", "Two coils cut off each spring. With your teeth?", "It is so low it has carpet burns."}},
    /* bare interior  */ {{"No back seats. Good. Nobody can watch what you do to this engine.", "I dropped a spanner in the back. It is still echoing.", "Light, loud, empty. Like my first flat."}},
    /* friend's map   */ {{"Who mapped this? Daz? Get out of my dyno.", "I opened Daz's file. My virus scanner fainted.", "Pulls like a train, does it? It is late and it smells funny.", "There was a smiley in the ignition table. A SMILEY."}},
    /* drilled discs  */ {{"I saw your brake discs. I stood behind the wall for the pull.", "Did you drill those discs, or shoot them?", "Nice discs. My nan crochets like that."}},
    /* EGR blank      */ {{"There is a Carliing can in your EGR. And you didn't bring me one.", "The EGR is blanked with lager. It runs a bit hoppy.", "Your gasket says 'please recycle'."}},
    /* gutted cat     */ {{"No catalyst. I can taste the numbers.", "Your cat is hollow. Mine is just fat.", "I have opened a window. And called a doctor."}},
    /* welded diff    */ {{"Who welded that diff, and was he looking?", "Your diff chirps. I threw it some bread.", "Dad's welding, is it? Bless him. Never again."}},
    /* fan switch     */ {{"I pressed the light switch and the fan came on. Of course it did.", "The fan never stops. My papers are in the car park.", "House wiring in a car. Is there a car wired in your house?"}},
    /* bricks         */ {{"There are bricks in your boot. Are you moving?", "I weighed the car. Then I weighed my life choices.", "Power to weight. You did the wrong half."}},
    /* cherry bomb    */ {{"Cherry Bomb. My dog is under the desk. So am I.", "I ran it once. Three towns called.", "The microphone quit. I mean the man holding it."}},
    /* cone filter    */ {{"That cone breathes soup. Hot, dusty soup.", "You paid to lose torque. I could have done that for half.", "Shiny cone. Is it for traffic?"}},
    /* tuning box     */ {{"I unplugged your tuning box. It weighed nothing. It did nothing. Well, damage.", "Two tuners in one car: me, and a blob of glue.", "The box lies to the ECU. I had to be the marriage counsellor."}},
    /* fake blow-off  */ {{"I looked for the turbo for half an hour. HALF AN HOUR.", "It goes psssht and nothing happens. Like my career.", "There is a loudspeaker where the turbo should be. I need a minute."}},
};
// He refuses: one of the parts below his 80 %. The page writes the part and its condition beside it.
enum Refusal : int { kNoEngine, kNoTurbo, kNoClutch, kNoCoil, kNoInjectors, kNoJets, kNoSeveral, kRefusals };
inline constexpr Say kTunerRefuses[kRefusals] = {
    /* engine    */ {{"I am a tuner, not a priest. That engine needs one.", "If I pull this to the red line, we will both be in the news.", "It knocked before I turned the key. No.", "I put my ear on it. It whispered 'please don't'.", "More power? It needs a pension.", "I like my roof where it is. Fix the engine."}},
    /* turbo     */ {{"That turbo has more wobble than a pub table.", "It would leave the engine bay before you leave third gear.", "I have hairdryers in better shape. I have no hair.", "One pull and it's shrapnel. I'm wearing my good shirt.", "Whistle? That turbo is gargling."}},
    /* clutch    */ {{"The rollers would never know you were here. The clutch just slips.", "I can tune the engine. I can't tune the smell.", "Revs went up, wheels had a rest. Come back with a clutch.", "It's not a clutch any more, it's a memory of one.", "You launch it at every light, don't you? It told me."}},
    /* coil      */ {{"One coil is dead. I don't do three-legged horses.", "It's firing on 'some'. I need 'all'.", "Your coil has gone to a better place. Buy its brother.", "I can't map a cylinder that isn't there, mate."}},
    /* injectors */ {{"Those injectors are blocked solid. What do you put in it, soup?", "Lean as a supermodel. I'm not touching it.", "One pull with those and we'll need a dustpan.", "I asked for fuel. It gave me excuses."}},
    /* jets      */ {{"The jets are full of muck. And I think a wasp.", "Clean the carb first. I'm not kissing it better.", "It coughed on me. Send it home, it's poorly.", "I can hear the dirt. Actual dirt."}},
    /* several   */ {{"I made a list of what works. It's a short list. It says 'horn'.", "This isn't a car, it's a jumble sale.", "Where do I start? At the scrapyard gate.", "I've seen better cars on bricks. Some of them were yours.", "Do you race it, or just hit it with things?", "Out. Workshop. Now. And take the smell with you."}},
};
// On what the car is.
enum Kind : int { kDieselCar, kCarburettorCar, kStockCar, kStockClutch, kWeakCoils, kNoFuel, kStockRods, kTired, kFullBackyard, kKinds };
inline constexpr Say kTunerCar[kKinds] = {
    /* diesel         */ {{"A diesel on my dyno. The rollers smell of chip fat now.", "Torque like a tractor, sound like a tractor. Respect.", "I mapped it. It clattered at me. I think that's thanks.", "Nice diesel. My overalls were white this morning."}},
    /* carburettors   */ {{"No laptop, just screws and swearing. The good old days.", "I tuned it with a screwdriver. My laptop felt left out.", "Carburettors! Hold my tea, and stand back a bit.", "Smells of petrol. Is it a leak? It's a personality."}},
    /* all stock      */ {{"Everything on it is standard. Even the air freshener.", "Stock engine. I did what I could. Now buy it something nice.", "Factory parts, all of it. Did you lose a bet?", "It's like tuning a toaster. A nice toaster, mind."}},
    /* turbo, clutch  */ {{"Big turbo, factory clutch. That's a lion on a dog lead.", "You bought a turbo and kept that clutch? Bold. Smelly, but bold.", "The engine says go, the clutch says 'which one of us?'"}},
    /* turbo, coils   */ {{"That boost blows the sparks out like birthday candles. Get better coils.", "Stock coils on this boost? They're writing their wills.", "Lots of boost, tiny sparks. Buy coils, not stickers."}},
    /* turbo, fuel    */ {{"Big turbo, tiny fuel pump. Like a pint through a straw.", "It wants more fuel than that pump has ever heard of.", "You feed that turbo with a pipette? Go to Fuel and spend."}},
    /* turbo, rods    */ {{"Big boost on factory rods. I'd park it near a broom.", "Those rods are made of cheese and trust.", "Forged internals next, or a window in the block. Your choice."}},
    /* parts 80 to 90 */ {{"It'll do. But the Workshop is over there, and it misses you.", "I heard a rattle. I turned the radio up. Get it looked at.", "Worn, but willing. Like me on a Monday."}},
    /* 5+ backyard    */ {{"I counted your 'mods'. Then I sat in my van for a while.", "Is this a car or a school project?", "Halfrauds called. They want you to stop.", "There's WD-41, glue and a prayer in here. In that order.", "Every bit of this car is a cry for help. I love it."}},
};
inline constexpr Say kTunerGood = {{"There. It was hiding behind a very boring map.", "Safe, green and quicker. I'm wasted here.", "Done. Mind the first corner, it comes sooner now.", "That'll wake the neighbours. In a good way.", "Mapped on tea and two Gregggs sausage rolls.", "Now it goes like it stole something.", "All readings green. Even my face is green, it's the fumes.", "It pulled so well I spilled my Red Bulll.", "Lovely curve, that. I'd hang it in my kitchen.", "Go on, race it. And then don't tell me how you broke it.", "I gave it a talking to. And some ignition.", "Better. Not good. Better."}};
inline constexpr Say kTunerBest = {{"That's all of it. Any more and it comes out through the bonnet.", "I squeezed it like the last bit of toothpaste. Done.", "Stop asking. It's a car, not a wishing well.", "You again? It's still finished.", "The rest is yours to find. I'm on my break.", "No charge. I like you. Don't tell anyone."}};
inline constexpr Say kTunerBeaten = {{"Your map beats mine. I don't want to talk about it.", "Did YOU do this? Do you want a job? The pay is awful.", "I've looked at your map. I've looked at mine. I'm going home.", "Better than mine. It must be the lighting in here."}};
inline constexpr Say kTunerBroke = {{"I work for money. Strange, I know.", "I counted that twice. Once was enough.", "For that, I can look at it. From here.", "Come back with a trophy. Or a wallet.", "Do I look like Daz? Daz takes crisps. I take cash.", "My laptop needs feeding, and so do I."}};
inline constexpr Say kTunerAmends = {{"Who left it like this? It was one pull from being a barbecue.", "Made it safe. That one's free, I couldn't sleep otherwise.", "That map was a bomb with number plates. Not any more."}};
} // namespace gt2::words
