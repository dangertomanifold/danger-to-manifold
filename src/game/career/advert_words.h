#pragma once
// What people write under their cars (adverts.cpp): the start says who sells, the end how. All made to fit three lines of the page together.
namespace gt2::career::words {
// Any car.
inline constexpr const char* kStarts[] = {
    "No lowballers, I know what I have.", "First to see will buy.", "Quick sale, wedding soon.", "Quick sale, divorce soon.", "My wife says it has to go.", "My husband does not know I am selling it.", "Only for a real enthusiast.",
    "Built, not bought.", "German drove it. Cried when he sold it.", "The previous owner was a doctor.", "The previous owner was a priest.", "I bought it for my son, he wanted a scooter.", "Baby on the way, dream on the way out.",
    "Selling because I bought another one.", "Selling because it is too fast for me.", "Selling because of the neighbours.", "Selling due to lack of parking space.", "It has more history than my family.", "Better than new, new ones break.",
    "The best one in the city. I checked them all.", "It starts every time. Almost.", "Not a scratch. The big dent does not count.", "Paint 9/10, driver 4/10.", "Photo is from the last owner. Or the one before.", "Drove to church, prayed on every corner.",
    "Belonged to a teacher, never above 5,000 rpm.", "Never raced. Except twice.", "Never drifted, the tyres were like that.", "The seat still remembers my grandfather.", "It is not old, it is mature.", "Not rust, patina.", "Low mileage for its mileage.",
    "Is this still available? Yes.", "Yes it is available. Yes really.", "Ask me anything, I know nothing.", "I am a private person, this is my twelfth car this month.", "Dealer? What dealer? My friend's car.", "Selling for a friend, he is shy.", "Selling for my cousin, he cannot come out right now.",
    "It has been in one film. You can hardly see it.", "Drove past a race track once. It wanted to go in.", "Smells of vanilla and bad decisions.", "The smell comes with the car.", "New battery! The rest is original.", "New air freshener, serviced car.", "Freshly washed, that alone is $200.",
    "Full tank, or so the needle says.", "Everything works that has to work.", "Air conditioning works by window.", "The radio only plays one song. It is a good one.", "Radio cassette included, tape is stuck, Italian hits.", "The horn works. Loudly. Sometimes by itself.",
    "Turns heads. Mostly because of the noise.", "It faces north when parked. Nobody knows why.", "The dog loved it. Hoover not included.", "Seats six if you know each other well.", "Pulls to the left, so do I.", "The clock is right twice a day.", "Investment car, will only go up. Trust me.",
    "Future classic, buy now, thank me in 2024.", "A rare colour. The factory made a mistake.", "One of one in this condition.", "One of 60,000, but this one is mine.", "Imported by sea, dried carefully.", "Came from Japan with a love letter in the glovebox.", "Straight from the autobahn, still warm.",
    "The mechanic knows it by name.", "The mechanic sends it a birthday card.", "My mechanic says do not sell. He has a mortgage.", "Tested by my mother-in-law. She survived.", "I cried when I bought it. I will cry when I sell it.", "Never let me down, only left me behind once.", "It was love. Now it is an advert.",
    "Grandma's car, grandma was in a hurry.", "Only women drove it. And one uncle.", "Only driven downhill to save the engine.", "Winter car, never seen summer.", "Summer car, melts in the rain.", "Garaged. The garage has no roof.", "Kept in a barn with very clean chickens.",
    "It knows the way to work by itself.", "Bought new by a man with a moustache.", "It was going to be a project. I have eleven projects.", "The project stops here, the budget stopped earlier.", "Insurance said no, my heart said yes.", "I lost my licence, you can win a car.", "My chiropractor asked me to sell it.",
    "If you have to ask the price, it is above.", "Honest advert: it is a car.", "Four wheels, one steering wheel, zero regrets.", "It has seen things.", "Reason for sale: standing in the way.", "Reason for sale: moving to a place with trams.", "Not my first advert, still my first buyer.", "Do not listen to the other adverts.",
    "My son learned to drive in it. He walks now.", "Faster than my brother's, ask him.", "Beats a new one at the lights, I tried.", "Everybody waves at it. Some with a fist.", "Reliable like a Sunday.", "It has a soul. It shows at 90.", "Drives like on rails, also turns like that."};
inline constexpr const char* kEnds[] = {
    "No test pilots.", "Swap for a PlayStation possible.", "Swap for a goat considered.", "Swap for a boat, a quad or a sofa.", "Drives straight if you hold it.", "Check engine light is just a sensor.", "Rust is only cosmetic.", "Price firm, I put in more than that.", "MOT was fine last year.",
    "No time wasters.", "No offers under the price.", "Do not write: last price?", "Last price is the first price.", "Cash only, small notes.", "I do not answer texts. Or calls.", "Call after ten, not before eleven.", "Viewing only in the dark.", "Viewing in the rain, it shines nicely.", "Do not ask about the noise.",
    "The noise is normal.", "The puddle is from the neighbour.", "Handbrake optional.", "Comes with half a tank.", "Free fuzzy dice.", "Free pine tree.", "Winter tyres in the boot, one of them.", "Spare key at my ex-wife's.", "Second key exists, I have seen it.", "Papers complete, almost.", "Ask for Uncle Marek.", "Ask for Big Dave.",
    "I will not send more photos.", "Photos do not show how nice it is.", "Photos do not show everything.", "Must see to believe.", "You will not find a better one here.", "Nothing to do, just drive.", "Only needs a wash.", "Just needs a new owner.", "Sold as seen, seen as sold.", "It will sell itself.", "I may change my mind.",
    "My wife answers the phone, be brief.", "Do not tell my wife the price.", "Bring your own battery, just in case.", "Bring a friend who can push.", "Coffee included.", "A handshake is a warranty.", "Warranty to the gate.", "Warranty until the first corner.", "Serious people only, clowns have a circus.", "Swap plus cash, your side.",
    "Delivery possible, if it starts.", "Will miss it. The road too.", "The sticker stays on, it holds the bumper.", "Do not drive behind it.", "Honk and I will come out.", "Price for today only, tomorrow also.", "If the advert is up, it is for sale.", "The spider in the mirror is called Gary."};
// The world's car markets, each laughing at itself.
inline constexpr const char* kWorld[] = {
    "German owner. Oil changed to the minute, with minutes of the meeting.", "German owner. Never exceeded the recommended happiness.", "Swiss owner. Even the ashtray is on time.", "Austrian owner, it yodels in third.", "Dutch owner, towed a caravan to every country.", "Dutch owner, price includes everything except the mats.",
    "Belgian owner. Smells of waffles, runs like chocolate.", "British owner. It apologises when it breaks down.", "British car, the oil leak means there is still oil.", "Always parked under a grey English sky. No sun damage.", "Scottish owner. The fuel gauge has never seen full.", "Irish owner. It only did one more race, then one more.",
    "Welsh farm car, the sheep signed the papers.", "French owner. It does not work in August.", "French owner, parked by ear in Paris.", "Italian owner. Horn like new, wait, no.", "Italian owner, driven with two hands. Neither on the wheel.", "My nonna fed it only premium.", "Spanish owner, never started between two and five.",
    "Portuguese owner, it goes for coffee by itself.", "Greek owner. The papers come tomorrow. Avrio!", "Turkish owner. Tea is ready, sit down, we talk price.", "Polish owner. My cousin can fix anything with tape.", "Polish owner. Boot fits two weeks of pierogi from mum.", "Polish mechanic: 'We will do it, it will work.' It works.", "Czech owner. Runs on petrol, I run on beer.",
    "Romanian owner. It crossed the Carpathians on two cylinders.", "Bulgarian owner, straight pipes, straight talk.", "Balkan owner. Slammed, loud, and family of nine fits.", "Hungarian owner, there is paprika in the vents.", "Ukrainian grandad fixed it with one spanner.", "Lithuanian import, it has been everywhere twice.",
    "Russian owner. Dashcam included, it saw everything.", "Finnish owner. He said 'it is OK'. That is a love poem.", "Finnish owner. Goes sideways to the shop.", "Swedish owner, assembled with one small hex key.", "Norwegian owner. It thinks rain is dry weather.", "Danish owner. Taxed three times, driven once.",
    "Icelandic owner, melted out of a glacier.", "Japanese owner. He bowed when he handed me the keys.", "Japanese owner. Two service books, one is a poem.", "Korean owner, washed twice a day.", "Indian uncle's car: best price, only for you, my friend.", "Nigerian uncle's car. It carried a wedding and the band.",
    "Egyptian owner. The horn is a language.", "Dubai import. Sand is free of charge.", "Australian car, check for spiders. Really.", "New Zealand car, it has been sideways since new.", "Texan owner. It is small, he said. It is not.", "Californian owner, it has a therapist.", "Canadian owner. Sorry about the rust, eh.",
    "Alaskan owner, air conditioning as new.", "Brazilian owner, corners like it dances.", "Mexican grandmother blessed it. Twice.", "Jamaican owner, it is never late, only relaxed.", "Argentinian owner, it passes on the outside.", "Multicultural car: German engine, Italian wiring, Polish tape.",
    "Bought in Germany, broken in France, fixed in Poland."};
inline constexpr const char* kWorldEnds[] = {
    "Price negotiable over tea.", "We shake hands, we drink, we count.", "Special price for my friend.", "Best price, brother, ask anybody.", "Alles gut, ja?", "Ciao, bring cash.", "Dobra cena, polecam.", "Mamma mia, what a car.", "C'est la vie.", "Sorry in advance.", "No haggling, I am Swiss.", "Haggling expected, I am offended without it.",
    "Come hungry, my mother cooks.", "Viewing after the siesta.", "Viewing after sauna.", "Discount if you like football. My team only.", "We speak English, a little, with hands.", "Translator not included."};
// A car as it left the factory.
inline constexpr const char* kStock[] = {
    "One owner, full service book.", "Driven to work and back. Always garaged.", "Company car, serviced on time.", "A family car. Never seen a track.", "Imported last year, all original.", "Original down to the ashtray.", "Never tuned, I am a grown-up.", "Untouched. Hard to find in this town.", "Service book thicker than a Bible.",
    "All receipts, even for the air freshener.", "Standard car, standard owner.", "Oil changed more often than my socks.", "Plastic still on the seats, do not ask.", "Boring in the best way.", "My accountant drove it, down to the last mile."};
inline constexpr const char* kClassic[] = {
    "A classic, dry stored for years.", "Restored at home, evening by evening.", "Belonged to my grandfather.", "Sunday drives only.", "They do not make them like this. For a reason.", "Older than me, runs better than me.", "Survived three governments and my brother.", "Seen more weddings than a priest.", "Chrome polished with love and toothpaste."};
inline constexpr const char* kTurbo[] = {
    "Turbo build, sold for the next project.", "Turbo kit fitted by a local shop. Very quick.", "Built for the drag strip, still road legal.", "Boosted. Bring a friend, it scares people.", "Has a turbo like a watermelon.", "Lag, lag, lag, church. Amen.", "It makes the stu-tu-tu. That alone is worth it.", "First you wait, then you pray.",
    "Dyno sheet framed in the living room.", "Tyres last two weeks, smiles last longer.", "Boost gauge goes where the numbers end.", "Fast enough to lose your licence in third."};
inline constexpr const char* kTuned[] = {
    "Tuned with care, all receipts.", "Used for track days, always warmed up.", "Tasteful mods, looks great.", "My first project car. It has to go.", "Every part from the catalogue, twice.", "Cost me a kitchen. And the wife who wanted it.", "Built on three magazines and one forum.", "Forum famous, ask for my username.",
    "The police know it and like it. Mostly.", "More receipts than sense.", "Loud, low, and very loud.", "My daily racer, sold with heavy heart."};
// A map of the last owner's (Advert::mapped), and only then. A good one, or what a liar says of a poor one.
inline constexpr const char* kMapGood[] = {
    "Mapped on a dyno, I have the sheet.",
    "Custom map, three hours on the rollers.",
    "Properly mapped. The tuner wore clean gloves.",
    "Mapped on the rollers, not on the ring road.",
    "Mapped by a man who whispers to engines.",
    "The map cost more than the wheels.",
    "It was mapped last year and has smiled since.",
    "The tuner kept a copy of this map for himself.",
    "Mapped with a laptop and a lot of coffee.",
    "The ECU speaks fluent horsepower.",
    "Every cell of the map done by hand."};
// There is power left in this map.
inline constexpr const char* kMapWeak[] = {
    "Map from the internet, final version 7.",
    "Mapped in a car park, between two showers.",
    "My brother-in-law mapped it. He owns a laptop.",
    "Mapped in one evening. There was football on.",
    "The map is half done, like my kitchen.",
    "The tuner said come back. I did not.",
    "Budget map, there is more in it.",
    "The map was paid for with a crate of beer.",
    "He mapped half of it, then his battery died.",
    "Mapped from a video. I skipped the boring part.",
    "A careful map. Very, very careful."};
// Either.
inline constexpr const char* kMapAny[] = {
    "Mapped by the last owner.",
    "It comes with a map. Not the paper kind.",
    "The last owner mapped it. He never said where.",
    "The ECU is mapped, I only drive it.",
    "Somebody has been in the ECU before me.",
    "Not the factory map. The factory was shy."};
// The lies of a man who knows better.
inline constexpr const char* kLies[] = {
    "Never abused.", "No known faults.", "Only driven to church and shops.", "Runs like new!", "No work needed.", "Mechanically perfect.", "Never let me down.", "Belonged to an old lady.", "Engine like a Swiss watch.", "The mileage is real, I swear.", "Does not take a drop of oil.", "Never saw the red line.", "Bulletproof engine.",
    "It has never been in a workshop!", "All lights go out. Almost at once.", "Zero to invest.", "Get in and drive to the end of the world.", "Clutch like new, I hardly used it.", "My hand on my heart: perfect.", "I would sell it to my mother.", "No smoke, only morning dew."};
// The lucky find, or what sounds like one.
inline constexpr const char* kGems[] = {
    "Belonged to my late uncle. I know nothing about cars.", "Found in a barn, engine rebuilt last month.", "Moving abroad, must go this week.", "One old lady owner. Full history.", "Won it in a raffle, I do not drive.", "Inherited. It takes the place of my canoe.", "I need the garage for a ping-pong table.", "Bank says sell. Best car I ever had.",
    "My ex's car. Make me an offer, any offer.", "Price as my wife set it. Hurry.", "It is too good for me.", "Grandpa kept it like a museum. I like bicycles."};
// It does not start.
inline constexpr const char* kSpares[] = {
    "Spares or repair. Ran when parked.", "Spares or repair. Will not start, probably just the battery.", "Spares or repair. My loss, your gain.", "For parts or for a brave man. Bring a trailer.", "Spares or repair. Made a bang, then silence.", "Easy fix for somebody who knows how.", "Easy fix, I just do not have the time. Since 1998.",
    "Engine is there. Some of it is in the boot.", "It has a window in the engine block.", "Perfect donor. The heart has stopped.", "It drove here. It will not drive back.", "Spares or repair. The radio works.", "Needs a small thing. The engine.", "Starts first time, if you push it off a hill.", "Good shell, two cats live in it.",
    "Ran fine until it did not.", "Ideal garden ornament or weekend project.", "Mechanic laughed. Then he stopped.", "90% complete. The 10% is important.", "Not dead, only resting.", "Selling the car, keeping the trauma.", "Oil light came on, I turned the music up.", "Spares or repair. It was like that when I got it.",
    "Free to whoever tows it. Almost free.", "It needs love, and pistons.", "Buy it before my wife calls the scrapyard."};
// What he says to an offer, on one line of the page (62 letters).
inline constexpr const char* kDeals[] = {
    "Deal. But you carry the bricks.", "Fine, take it before my wife hears the price.", "OK. My grandmother will cry, but OK.", "Deal! Bring cash and a rope.", "For you, my friend, special price.", "You are robbing me. When can you come?",
    "OK, but the air freshener stays with me.", "Deal. No returns, no refunds, no phone calls.", "Fine. In my village we would have tea first.", "You drive a hard bargain. Drive the car softer.", "Sold! I would have taken less. Forget I said that.",
    "OK. The roof rack is extra. Joking. Half joking.", "Agreed. Shake hands, count your fingers.", "Deal. My cousin will say I am crazy.", "OK boss, you win. Pick it up today, please.", "Fine, but I keep half a tank."};
inline constexpr const char* kCounters[] = {
    "My friend, for that price I give you the key only.", "Meet me halfway. My half is bigger.", "I have four children and a boat. Pay more.", "Let us be serious, this is my last but one price.", "My uncle offered more and he hates me.",
    "I can go down a little. My knees hurt already.", "Ayy, you are killing me. Here is a better price.", "In Italy we shout first, then we agree. A bit less, OK.", "German price: calculated, checked, slightly lower.", "British politeness allows me to drop a little.",
    "One more like that and I need a drink. Here you go.", "Inshallah we agree. Not at that price, though.", "OK, minus the winter tyres.", "Swedish honesty: I hoped nobody would ask. A bit less.", "For cash and today, a bit less.", "My wife just nodded. That means a bit less."};
inline constexpr const char* kNos[] = {
    "No lowballers. I know what I have.", "Is that an offer or a phone number?", "For that money you can take a photo with it.", "The tyres alone cost more.", "Ha ha. Good one. And now the real offer?", "I will rather let it rust. It started already.",
    "Try again, with a bigger number.", "That was the price in 1987.", "My dog offered more.", "No. But you may smell the seats."};
inline constexpr const char* kFirm[] = {
    "That was my last word.", "The price is the price.", "Final price. My cousin agrees.", "I said last price, brother. Last means last.", "Not a dollar less. I have principles and debts.", "Take it or leave it, but close the gate.",
    "Fixed price. Like in a Swiss shop.", "The calculator is broken now."};
inline constexpr const char* kInsulted[] = {
    "You insult me, my car and my mother. Goodbye.", "Buy a bicycle! *click*", "I would rather drive it into a lake. *click*", "Blocked. Reported. Forgotten.", "In my country people were banned for such an offer.", "My number is not for comedians. *click*",
    "Go and haggle with your toaster. *click*", "Do you also ask for free bread? Goodbye.", "Sold. Not to you. To anybody else.", "I am not angry, I am disappointed. *click*"};
inline constexpr const char* kCaught[] = {
    "A scanner? You call me a liar? Goodbye!", "What codes? Your gadget is broken. *click*", "The clock is right, the calendar is wrong. *click*", "Are you from the police? *click*", "It never did that before you came. Goodbye.", "My brother-in-law said this would happen. *click*"};
} // namespace gt2::career::words
