#pragma once
// The cars of the disc and of GT4 we took out of the game on 30.12.2026 (his marks in saves/car-review.txt), and what stands in for them.
// Nothing is deleted: the rows stay in the tables for the saves, a car in the garage goes on working. Included by car_info.cpp only.
#include <utility>
namespace gt2::withdrawn {
inline constexpr char kCars[] =
    "a2bgn a2bin a2bsn a2gln a2gsn a2swn ademn adgln adlxn bistn bj15n bjjrr bjxjn d-phr dcaen dcchn dcien dcnan dcnrn dcphn dcptn dcsen "
    "efcon fv30n fv4gn fv60r gatlr gm16n gvbgr gvnbn h28wn h2awn h2l8n h2lin h2lon h2man h2mwn h2ztn hacsn hacwn ily3n ioe9n ioisr iolln "
    "k2z2n k2z3n ld6cn ld7vn m2g4n m2m8n mftgn mfton mftrn mftxn n2pwn n2snn q2m2n q2m4n q2m8n q2mcn q2mvn q2o4n q2oen q2opn q2s4n q2stn "
    "q2ten q2x4n s2pmn s2psn t2can t2prn t2spn t2trn t2vzn tlevn tm2sn tm2vn ttrnn uf90n ulpsn umcon uss1n uv12n uv2lr x2ksn x2w8n x2wfn "
    "x2wrn x2wsn z0042 z0055 z0070 z0076 z0079 z0080 z0081 z0085 z0089 z0090 z0113 z0130 z0144 z0149 z0154 z0155 z0163 z0190 z0199 z0219 "
    "z0230 z0284 z0294 z0311 z0326 z0346 z0352 z0406 z0430 z0431 z0441 z0442 z0444 z0448 z0457 z0458 z0469 z0472 z0488 z0495 z0505 z0511 "
    "z0527 z0530 z0554 z0565 z0570 z0585 z0591 z0595 z0602 z0603 z0619 z0620 z0669 z0678 z0711 z0715 z0732 z0737 z0749 z0752 z0755 z0819 "
    "z0840 z0860 z0869 z0897 z0929 z0930 z0935 z0951 z0996 z1001 z1037 z1038 z1057 z1074 z1075 z1076 z1077 ";
// The same car in both games (31.12.2026): with GT4's cars in the game its better model is sold, raced and won, and the disc's one is hidden.
// Road cars only: the disc's racing cars are far stronger than GT4's.
inline constexpr std::pair<const char*, const char*> kSameCar[] = {
    {"a28sn", "z0509"}, {"a2azn", "z0694"}, {"a2rrn", "z0971"}, {"afc7n", "z1005"}, {"afd7n", "z1013"}, {"afo7n", "z1006"}, {"afr7n", "z1004"},
    {"altsn", "z0623"}, {"an16n", "z0630"}, {"arodn", "z0641"}, {"bjkrn", "z0544"}, {"bmmgn", "z0664"}, {"bu41n", "z0581"}, {"buc1n", "z0601"},
    {"buc9n", "z0777"}, {"cc69n", "z0031"}, {"ccamn", "z0032"}, {"ccrvn", "z0040"}, {"dvpgn", "z0756"}, {"efkan", "z0059"}, {"fcx3n", "z0754"},
    {"fp1rn", "z0838"}, {"fp1sn", "z0774"}, {"fp26n", "z0412"}, {"fp27n", "z0412"}, {"fp46n", "z0775"}, {"frcsn", "z0334"}, {"gas3n", "z0400"},
    {"gas4n", "z0807"}, {"gattn", "z0320"}, {"gmsln", "z0796"}, {"gotin", "z0390"}, {"gv48n", "z0053"}, {"h2a0n", "z1026"}, {"h2a2n", "z0417"},
    {"h2ben", "z0137"}, {"h2bfn", "z0596"}, {"h2bzn", "z0597"}, {"h2crn", "z0204"}, {"h2irn", "z0203"}, {"h2psn", "z0866"}, {"h2s2n", "z0515"},
    {"h2scn", "z0213"}, {"h2ssn", "z0531"}, {"hairn", "z0750"}, {"hcrxn", "z0758"}, {"hcvon", "z0037"}, {"hcvrn", "z0821"}, {"hdesn", "z0687"},
    {"hinrn", "z0688"}, {"hnsbn", "z0901"}, {"hnsnn", "z0068"}, {"hnsrn", "z0293"}, {"hnssn", "z0825"}, {"hnsxn", "z0823"}, {"ia54n", "z0805"},
    {"iag4n", "z0392"}, {"iictn", "z0327"}, {"iio5n", "z0876"}, {"ildvn", "z0829"}, {"ilstn", "z0533"}, {"io19n", "z0762"}, {"ioesn", "z0340"},
    {"ioeun", "z0763"}, {"iogtn", "z0446"}, {"iomsn", "z0764"}, {"k2zzn", "z0551"}, {"ldvan", "z0806"}, {"m2g2n", "z0965"}, {"m2g5n", "z0211"},
    {"m2g6n", "z0302"}, {"m2min", "z0353"}, {"m2mrn", "z1015"}, {"m2r6n", "z0459"}, {"m2srn", "z1018"}, {"m2ttn", "z1022"}, {"mecln", "z0099"},
    {"mftnn", "z0051"}, {"mgnon", "z1017"}, {"mgntn", "z1025"}, {"mgtmn", "z1014"}, {"mgton", "z1016"}, {"mgttn", "z1024"}, {"mlnnn", "z0301"},
    {"mlnon", "z0931"}, {"n-00n", "z0766"}, {"n-18n", "z0104"}, {"n18nn", "z0608"}, {"n230n", "z0377"}, {"n231n", "z0102"}, {"n24nn", "z0496"},
    {"n24rn", "z0716"}, {"n24vn", "z0492"}, {"n24zn", "z0279"}, {"n270n", "z0482"}, {"n271n", "z0837"}, {"n284n", "z0726"}, {"n28gn", "z0727"},
    {"n2cun", "z0306"}, {"n2man", "z0158"}, {"n2rtn", "z0557"}, {"n2stn", "z0025"}, {"n2sxn", "z0512"}, {"n2syn", "z0923"}, {"nl33n", "z0481"},
    {"nm32n", "z0911"}, {"npron", "z0873"}, {"nq13n", "z0919"}, {"nq15n", "z0922"}, {"nq23n", "z0920"}, {"nr02n", "z0906"}, {"nr32n", "z0907"},
    {"nr33n", "z0913"}, {"nr34n", "z0915"}, {"ns13n", "z0077"}, {"ns15n", "z0644"}, {"ns23n", "z0307"}, {"nt32n", "z0308"}, {"nv12n", "z0909"},
    {"nv22n", "z0773"}, {"nv33n", "z0721"}, {"nv34n", "z0489"}, {"q2min", "z0146"}, {"s222n", "z0451"}, {"s2i4n", "z0735"}, {"s2i5n", "z0736"},
    {"s2i6n", "z0797"}, {"s2lgn", "z0123"}, {"s2r6n", "z0379"}, {"s2w6n", "z0309"}, {"sipbn", "z0734"}, {"sipsn", "z0733"}, {"slgan", "z0122"},
    {"t211n", "z0109"}, {"t22gn", "z0604"}, {"t22hn", "z0604"}, {"t285n", "z0841"}, {"t291n", "z1049"}, {"t292n", "z0464"}, {"t2a1n", "z1031"},
    {"t2con", "z0811"}, {"t2crn", "z0111"}, {"t2cyn", "z0436"}, {"t2isn", "z0464"}, {"t2lvn", "z0112"}, {"t2mgn", "z0783"}, {"t2msn", "z1048"},
    {"t2srn", "z0534"}, {"t2ssn", "z0082"}, {"t2svn", "z0739"}, {"tcegn", "z0780"}, {"tlv1n", "z0063"}, {"tmr2n", "z0207"}, {"tsoan", "z1035"},
    {"tspon", "z0784"}, {"ttr1n", "z0810"}, {"uftan", "z0285"}, {"ulsbn", "z0665"}, {"um67n", "z0576"}, {"uscon", "z0315"}, {"vcs6n", "z0176"},
    {"vgr5n", "z0785"}, {"vst6n", "z0187"}, {"x2a8n", "z0933"}, {"x2asn", "z0029"}, {"x2azn", "z0933"}, {"x2cpn", "z0435"}};
// Another body with the same tune: a rival goes on being as fast as the car it replaces (its own tune in a one-make cup, if that is stronger).
// A stand-in that is itself in kSameCar becomes GT4's model of it.
inline constexpr std::pair<const char*, const char*> kRivals[] = {
    {"a2bgn", "m2g2n"}, {"a2gln", "a-emn"}, {"a2gsn", "a-emn"}, {"ademn", "a-emn"}, {"adgln", "a-emn"}, {"adlxn", "a-emn"}, {"a2swn", "m2nsn"},
    {"n2pwn", "n2s4n"}, {"h28wn", "s2lwn"}, {"bistn", "vs12n"}, {"iolln", "v-rbr"}, {"gatlr", "t29lr"}, {"fv60r", "a2l7r"}, {"uv2lr", "m2tlr"},
    {"bj15n", "bjkrn"}, {"bjxjn", "bjk8n"}, {"dcaen", "ufm9n"}, {"dcien", "uftan"}, {"dcsen", "effgn"}, {"efcon", "ufcrn"}, {"ulpsn", "dvprn"},
    {"dcphn", "vch2n"}, {"dcchn", "um67n"}, {"fv30n", "frcsn"}, {"fv4gn", "ioesn"}, {"uv12n", "hnssn"}, {"h2lon", "t2svn"}, {"h2l8n", "x2aln"},
    {"hacsn", "hcfnn"}, {"ily3n", "iipun"}, {"ioe9n", "ios4n"}, {"ld6cn", "ios2n"}, {"ld7vn", "ld7cn"}, {"q2m8n", "x2aln"}, {"q2oen", "q2trn"},
    {"q2o4n", "q2txn"}, {"q2ten", "m2p8n"}, {"q2stn", "q2txn"}, {"q2s4n", "q2trn"}, {"q2x4n", "q2mon"}, {"x2wrn", "q2txn"}, {"umcon", "h2prn"},
    {"dcnan", "z0381"}, {"dcnrn", "z0381"}, {"gvnbn", "gvlun"}, {"gvbgr", "gvlun"}, {"t2can", "s2lwn"}, {"t2spn", "t2mtn"}, {"t2vzn", "t2svn"},
    {"uss1n", "uscon"}, {"x2ksn", "x2aln"}, {"x2w8n", "q2mon"}};
inline constexpr std::pair<const char*, const char*> kPrizes[] = {
    {"d-phr", "a2mkr"}, {"dcphn", "hnssn"}, {"dcptn", "us50n"}, {"ulpsn", "cc67n"}, {"uf90n", "uf40n"}, {"h2man", "h2min"}, {"h2mwn", "s2lwn"},
    {"k2z2n", "n2m4n"}, {"k2z3n", "k2zzn"}, {"t2vzn", "t2svn"}};
// The licence tests keep the handling of the old car, so the medal times stay right.
inline constexpr std::pair<const char*, const char*> kLicences[] = {
    {"a2gln", "gvp6n"}, {"efcon", "fp46n"}, {"mftxn", "mftnn"}, {"t2vzn", "gvp6n"}};
}
