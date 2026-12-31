#include "game/audio/engine_kits.h"
#include "game/audio/sound_files.h"

#include <initializer_list>
#include <set>

#include "gt2formats/car_info.h"

namespace gt2::audio {
namespace {

std::set<uint32_t> Pack(std::initializer_list<const char*> ids) {
    std::set<uint32_t> s;
    for (const char* id : ids) s.insert(PackCarId(id));
    return s;
}

template <size_t N>
std::span<const uint8_t> Bytes(const uint64_t (&words)[N], size_t size) { return {reinterpret_cast<const uint8_t*>(words), size}; }

} // namespace

EngineFamily EngineFamilyOf(uint32_t carId) {
    // Every Toyota and Lexus with a 1JZ or 2JZ, the ones sold without a turbo too. The '93 and the '88 Supra have the 7M; the JGTC
    // Supras from GT4 have a four or a V8, those from GT2 are listed with a six.
    static const std::set<uint32_t> jz = Pack({
        "t-rdn", "t2a1n", "t2a3n", "t2o3n", "t2s3n", "t2scr", "t2sdr", "t2sor", "t2srn", "t2ssn", "t2t8n", "t2x3n", "tchsn", "tchvn", "tm2sn", "tm2vn",
        "tsoan", "tsonn", "tsoon", "tsorn", "tsplr", "tspnn", "tspon", "tsprn", "z0082", "z0466", "z0534", "z0535", "z0784", "z1031", "z1032", "z1033",
        "z1035"});
    // RB20, RB25, RB26, RB28 and RB30: Skyline, Stagea, the tuners' and the GT cars built on them.
    static const std::set<uint32_t> rb = Pack({
        "k231n", "k232n", "k233n", "k234n", "n-00n", "n231n", "n234n", "n24pn", "n24rn", "n24vn", "n260n", "n280n", "n284n", "n28gn", "n2d3r", "n2d8r",
        "n2g7r", "n2gcr", "n2gkr", "n2gpr", "n2gur", "n2gzr", "n2m2n", "n2m3n", "n2m4n", "n2r4n", "n2rnn", "n2s4n", "n2sgn", "n432n", "nl33n", "nm32n",
        "nn32n", "nr02n", "nr32n", "nr33n", "nr34n", "nt32n", "nt33n", "nv12n", "nv22n", "nv33n", "nv34n", "z0102", "z0182", "z0210", "z0234", "z0308",
        "z0351", "z0401", "z0433", "z0470", "z0481", "z0485", "z0489", "z0490", "z0491", "z0492", "z0493", "z0494", "z0542", "z0716", "z0717", "z0719",
        "z0720", "z0721", "z0722", "z0723", "z0724", "z0726", "z0727", "z0766", "z0770", "z0773", "z0859", "z0863", "z0906", "z0907", "z0908", "z0909",
        "zns2n", "z0910", "z0911", "z0912", "z0913", "z0914", "z0915", "z0916", "z0917", "z0938", "z0940"});
    static const std::set<uint32_t> bmw = Pack({
        "gb0cn", "gb28n", "gb2cn", "gb52n", "gbc3n", "gbc8n", "z0385", "z0653", "z0654", "z0674", "z0812", "zbe8n", "zbf8n", "zbm3n", "zbtdn"});
    static const std::set<uint32_t> m54 = Pack({"z0655", "zbc3n", "zbc5n", "zbd0n", "zbd3n", "zbd5n"}); // E46 320i, 325, 330 and the Z4 3.0
    static const std::set<uint32_t> ae86 = Pack({"tlv1n", "tlvon", "ttr1n", "ttron", "z0063", "z0345", "z0810", "zto2n"});
    // Every Subaru with a flat four; all of them have a turbo.
    static const std::set<uint32_t> subaru = Pack({
        "s222n", "s2a6n", "s2cir", "s2fon", "s2i4n", "s2i5n", "s2i6n", "s2irr", "s2iwn", "s2lbn", "s2lgn", "s2lwn", "s2nin", "s2nwn", "s2r4n", "s2r5n",
        "s2r6n", "s2w4n", "s2w5n", "s2w6n", "s2wwn", "sipan", "sipbn", "sipcn", "sipdn", "siprn", "sipsn", "siptn", "sipwn", "sipxr", "sipzn", "slgan",
        "slgbn", "slgnn", "slgwn", "z0057", "z0058", "z0118", "z0119", "z0121", "z0122", "z0123", "z0124", "z0162", "z0180", "z0309", "z0358", "z0359",
        "z0379", "z0451", "z0452", "z0456", "z0733", "z0734", "z0735", "z0736", "z0778", "z0797", "z0932", "zsu1n", "zsu3n"});
    // The 1.6 DOHC VTEC: Civic EG and EK, CR-X, del Sol, the Type R's too. Not our Civic 1.3.
    static const std::set<uint32_t> b16 = Pack({
        "h2cfn", "h2crn", "h2csn", "h2m2n", "h2mcn", "h2mdn", "h2scn", "hcfnn", "hcfon", "hcrxn", "hcvnn", "hcvon", "hcvrn", "hdern", "hdesn", "z0037",
        "z0204", "z0213", "z0660", "z0684", "z0685", "z0686", "z0687", "z0758", "z0821"});
    static const std::set<uint32_t> dieselSix = Pack({"zbcdn", "zbcdr", "zbddn", "zbn3n"}); // BMW 330d, 330Cd and its race car: a new diesel six goes here
    static const std::set<uint32_t> dieselFour = Pack({"zse1n", "zvgdn", "zbdbn", "zaa9n", "zia4n", "zmc2n", "zph2n", "zaj4n", "ztc2n", "zhd2n", "zff8n", "zaa3n", "zov2n"}); // BMW 320d: a new diesel four with a turbo goes here
    static const std::set<uint32_t> oldDieselFour = Pack({"zvgsn", "zct5n", "zpa6n", "zpd3n", "zvl7n", "zcx2n"}); // Citroen C15 D, Peugeot 106 D: a new diesel four sold without a turbo goes here
    static const std::set<uint32_t> evo2 = Pack({"zmt3n", "z0362", "z0575"}); // Mercedes 190 E 2.5-16 Evolution II, the touring car and the road car
    static const std::set<uint32_t> b58 = Pack({"zbh5n", "zbj5n"}); // sold with a turbo: M140i, M135i
    static const std::set<uint32_t> ae86Street = Pack({"zto6n"}); // Tsuchiya's street AE86
    static const std::set<uint32_t> tjet = Pack({"zfp1n"}); // Punto Evo 1.4
    static const std::set<uint32_t> polonez = Pack({"zfs1n", "zfs2n", "zfs8n", "zfs9n"}); // FSO Polonez 1.5, all three
    static const std::set<uint32_t> fiat126 = Pack({"zft6n", "zft2n"}); // Fiat 126p
    // Two rotors and a turbo. Those without one (RX-8, 110S), with three (Cosmo Type-E, the GT cars) and the 787B sound another way.
    static const std::set<uint32_t> rotary = Pack({
        "a-a7r", "a222n", "a28bn", "a28rn", "a28sn", "a2gcn", "a2l7r", "a2mkr", "a2rbn", "a2rrn", "a2rsn", "a2rzn", "a2spn", "acosn", "afa7n", "afb7n",
        "afc7n", "afd7n", "afn7r", "afo7n", "afr7n", "afx7n", "z0194", "z0205", "z0508", "z0509", "z0510", "z0918", "z0971", "z1003", "z1004", "z1005",
        "z1006", "z1007", "z1008", "z1009", "z1010", "z1011", "z1012", "z1013"});
    return jz.contains(carId) ? EngineFamily::kJz : rb.contains(carId) ? EngineFamily::kRb : bmw.contains(carId) ? EngineFamily::kBmwSix 
         : ae86.contains(carId) ? EngineFamily::kAe86 : subaru.contains(carId) ? EngineFamily::kSubaru : b16.contains(carId) ? EngineFamily::kB16
         : m54.contains(carId) ? EngineFamily::kM54 : dieselSix.contains(carId) ? EngineFamily::kDieselSix
         : dieselFour.contains(carId) ? EngineFamily::kDieselFour : rotary.contains(carId) ? EngineFamily::kRotary
         : oldDieselFour.contains(carId) ? EngineFamily::kOldDieselFour : evo2.contains(carId) ? EngineFamily::kEvo2 : b58.contains(carId) ? EngineFamily::kB58
         : ae86Street.contains(carId) ? EngineFamily::kAe86Street : tjet.contains(carId) ? EngineFamily::kTjet
         : polonez.contains(carId) ? EngineFamily::kPolonez : fiat126.contains(carId) ? EngineFamily::kFiat126 : EngineFamily::kOther;
}

EngineKit EngineKitOf(uint32_t carId, bool turbo) {
    switch (EngineFamilyOf(carId)) {
        case EngineFamily::kJz: return turbo ? EngineKit::kJz : EngineKit::kNone;
        case EngineFamily::kRb: return turbo ? EngineKit::kRb : EngineKit::kNone;
        case EngineFamily::kBmwSix: return turbo ? EngineKit::kB58 : EngineKit::kBmw;
        case EngineFamily::kM54: return turbo ? EngineKit::kM54Turbo : EngineKit::kM54;
        case EngineFamily::kAe86: return EngineKit::kAe86;
        case EngineFamily::kSubaru: return EngineKit::kBoxer;
        case EngineFamily::kB16: return EngineKit::kB16;
        case EngineFamily::kDieselSix: return EngineKit::kDiesel;
        case EngineFamily::kDieselFour: return EngineKit::kTdi;
        case EngineFamily::kRotary: return EngineKit::kRotary;
        case EngineFamily::kOldDieselFour: return EngineKit::kXud;
        case EngineFamily::kEvo2: return EngineKit::kEvo2;
        case EngineFamily::kB58: return EngineKit::kB58;
        case EngineFamily::kAe86Street: return EngineKit::kAe86Street;
        case EngineFamily::kTjet: return EngineKit::kTjet;
        case EngineFamily::kPolonez: return EngineKit::kGta;
        case EngineFamily::kFiat126: return EngineKit::kTwin;
        default: return EngineKit::kNone;
    }
}

const char* EngineKitName(EngineKit kit) {
    static constexpr const char* kNames[] = {"2jz", "rb26", "e36", "ae86", "boxer", "b16", "diesel6", "m54", "tdi", "13b", "xud", "evo2", "b58", "ae86street", "tjet", "gta", "126p", "m54t"};
    static_assert(std::size(kNames) >= size_t(kEngineKits));
    return kit == EngineKit::kNone ? "" : kNames[size_t(kit)];
}

// The program has no recordings: the engines are computed (computed_engines.h), the disc's own or in files beside it. A turbo is heard
// beside its engine and never over it: each whine about 10 dB below.
EngineKitData EngineKitDataOf(EngineKit kit) {
    static constexpr unsigned kPercent[] = {140, 110, 100, 100, 75, 100, 120, 100, 100, 100, 100, 100, 110, 100, 160, 100, 100, 110};
    static_assert(std::size(kPercent) >= size_t(kEngineKits));
    if (kit == EngineKit::kNone) return {};
    return {{}, {}, SoundFile(std::string(EngineKitName(kit)) + "-whine.adpcm"), kPercent[size_t(kit)]};
}

} // namespace gt2::audio
