#pragma once
// Old petrol engines with two valves a cylinder. The tables only say OHV, SOHC or DOHC, and neither camshaft count tells the number
// of valves (a Honda SOHC has four, a Jaguar E-Type's DOHC two), so the cars are listed. Left out: diesels, rotaries, boxers.
#include <set>
#include <string>

namespace gt2::audio {

inline bool OldTwoValve(const std::string& carId) {
    static const std::set<std::string> cars{
        // Fours: Mini, Ka, 106 Rallye, Golf I, New Beetle 2.0, Fiat, Starlet, March, Lotus twin cams, BMW M40 and M43, and the classics of GT4
        "brm1r", "brmcn", "brmin", "efkan", "fp1rn", "gvnbn", "ii50n", "ii60n", "iipun", "t261n", "n2mtn", "ios2n", "ios4n", "ioeun", "zbd6n", "zbt6n", "zvg1n", "zb02n", "zar1n", "znb5n", "zcs7n", "zrc2n",
        "z0021", "z0028", "z0052", "z0059", "z0095", "z0127", "z0135", "z0150", "z0156", "z0167", "z0170", "z0172", "z0173", "z0354", "z0366", "z0430",
        "z0573", "z0582", "z0651", "z0661", "z0663", "z0671", "z0672", "z0691", "z0692", "z0693", "z0699", "z0700", "z0704", "z0706", "z0711", "z0712",
        "z0714", "z0725", "z0742", "z0763", "z0767", "z0768", "z0800", "z0838", "z0894", "z0948", "z0960", "z1030",
        // Twins: Fiat 500 and 126p, Honda N360, Z, Life Step Van, Today
        "iio5n", "z0027", "z0131", "z0136", "z0352", "z0594", "z0875", "z0876", "zft6n", "zft2n",
        // Audi quattro
        "z0652",
        // Straight sixes: 240Z, 280Z, 2000GT, Celica XX, DB6, E-Type, 300 SL, Skyline 2000GT-B, Corvette C1, DOME ZERO
        "n24zn", "t22hn", "t22gn", "t2xxn", "ld6cn", "z0107", "z0279", "z0295", "z0380", "z0387", "z0598", "z0604", "z0707", "z0924",
        // V6: Stratos, GNX, 300ZX (Z31), DeLorean
        "ilstn", "z0393", "z0533", "z0564", "z0708", "z1027",
        // V8, V10 and V12: America, GT40, TVR, Aston Martin V8, Viper, BMW 750i
        "c-30n", "c427n", "cc67n", "cc69n", "cc82n", "ccamn", "ccrcn", "ccrvn", "ccssn", "dcc1n", "dcchn", "uf40n", "uf4lr", "ufm9n", "ufmun", "ulcun", "ulgxn",
        "ulrrn", "ulsbn", "um67n", "us35n", "us36n", "us50n", "us51n", "usccr", "uscon", "uvw8n", "vc50n", "vce5n", "vch2n", "vch5n", "vcrbn", "vgr5n", "vgrfn",
        "ldvan", "dvpgn", "dvprn", "z0031", "z0032", "z0036", "z0040", "z0041", "z0043", "z0069", "z0312", "z0315", "z0316", "z0567", "z0576", "z0657", "z0662",
        "z0665", "z0676", "z0679", "z0731", "z0756", "z0785", "z0804", "z0806", "z0814", "z0817", "z0818", "z0937", "z1068", "z1069", "zbq7n"};
    return cars.contains(carId);
}

} // namespace gt2::audio
