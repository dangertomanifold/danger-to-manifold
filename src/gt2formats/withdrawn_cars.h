#pragma once
// The cars of the disc and of GT4 we took out of the game on 30.12.2026 (his marks in saves/car-review.txt), and what stands in for them.
// Nothing is deleted: the rows stay in the tables for the saves, a car in the garage goes on working. Included by car_info.cpp only.
#include <utility>
namespace gt2::withdrawn {
inline constexpr char kCars[] =
    "a2bgn a2bin a2bsn a2gln a2gsn a2swn ademn adgln adlxn bistn bj15n bjjrr bjxjn d-phr dcaen dcchn dcien dcnan dcnrn dcphn dcptn dcsen "
    "efcon fv30n fv4gn fv60r gatlr h28wn h2awn h2l8n h2lin h2lon h2man h2mwn h2ztn hacsn hacwn ily3n ioe9n ioisr iolln ld6cn ld7vn m2g4n "
    "m2m8n mftgn mfton mftrn mftxn n2pwn q2m2n q2m4n q2m8n q2mcn q2mvn q2o4n q2oen q2opn q2s4n q2stn q2ten q2x4n t2prn uf90n ulpsn umcon "
    "uv12n uv2lr uvw8n x2wrn z0042 z0055 z0076 z0079 z0080 z0130 z0144 z0149 z0154 z0155 z0199 z0294 z0306 z0311 z0346 z0352 z0406 z0441 "
    "z0442 z0444 z0457 z0458 z0469 z0472 z0488 z0495 z0511 z0527 z0554 z0565 z0570 z0591 z0595 z0619 z0620 z0669 z0678 z0711 z0715 z0749 "
    "z0752 z0755 z0819 z0860 z0869 z0897 z0929 z0930 z0935 z0951 z0996 z1001 z1057 z1074 z1075 z1077 ";
// Another body with the same tune: a rival goes on being as fast as the car it replaces (its own tune in a one-make cup, if that is stronger).
inline constexpr std::pair<const char*, const char*> kRivals[] = {
    {"a2bgn", "m2g2n"}, {"a2gln", "a-emn"}, {"a2gsn", "a-emn"}, {"ademn", "a-emn"}, {"adgln", "a-emn"}, {"adlxn", "a-emn"}, {"a2swn", "m2nsn"},
    {"n2pwn", "n2s4n"}, {"h28wn", "s2lwn"}, {"bistn", "vs12n"}, {"iolln", "v-rbr"}, {"gatlr", "t29lr"}, {"fv60r", "a2l7r"}, {"uv2lr", "m2tlr"},
    {"bj15n", "bjkrn"}, {"bjxjn", "bjk8n"}, {"dcaen", "ufm9n"}, {"dcien", "uftan"}, {"dcsen", "effgn"}, {"efcon", "ufcrn"}, {"ulpsn", "dvprn"},
    {"dcphn", "vch2n"}, {"dcchn", "um67n"}, {"fv30n", "frcsn"}, {"fv4gn", "ioesn"}, {"uv12n", "hnssn"}, {"uvw8n", "ilstn"}, {"h2lon", "t2svn"},
    {"h2l8n", "x2ksn"}, {"hacsn", "hcfnn"}, {"ily3n", "iipun"}, {"ioe9n", "ios4n"}, {"ld6cn", "ios2n"}, {"ld7vn", "ld7cn"}, {"q2m8n", "x2w8n"},
    {"q2oen", "q2trn"}, {"q2o4n", "q2txn"}, {"q2ten", "m2p8n"}, {"q2stn", "q2txn"}, {"q2s4n", "q2trn"}, {"q2x4n", "q2mon"}, {"x2wrn", "x2wfn"},
    {"umcon", "h2prn"}, {"dcnan", "z0381"}, {"dcnrn", "z0381"}};
inline constexpr std::pair<const char*, const char*> kPrizes[] = {
    {"d-phr", "a2mkr"}, {"dcphn", "hnssn"}, {"dcptn", "us50n"}, {"ulpsn", "cc67n"}, {"uf90n", "uf40n"}, {"h2man", "h2min"}, {"h2mwn", "t2can"}};
// The licence tests keep the handling of the old car, so the medal times stay right.
inline constexpr std::pair<const char*, const char*> kLicences[] = {
    {"a2gln", "t2vzn"}, {"efcon", "fp46n"}, {"mftxn", "mftnn"}};
}
