#include "gt2formats/vtec.h"

#include <map>

#include "gt2formats/car_info.h"
#include "gt2formats/dyno_tune.h"
#include "gt2formats/gtmode_tables.h"

namespace gt2::vtec {

Engine EngineOf(uint32_t carId) {
    static const std::map<uint32_t, Engine> cars = [] {
        std::map<uint32_t, Engine> m;
        Kind kind = Kind::kLift;
        const char* name = "VTEC";
        const auto add = [&](Engine e, std::initializer_list<const char*> ids) { e.kind = kind, e.name = name; for (const char* id : ids) m.emplace(PackCarId(id), e); };
        add({5200, 4500}, {"hcrxn", "hcfon", "hcvon", "h2m2n", "z0758"});                                                       // B16A, CR-X and Civic of 1989
        add({5500, 4800}, {"h2cfn", "h2csn", "h2mdn", "h2mfn", "hcfnn", "hcvnn", "hdern", "hdesn", "z0037", "z0684", "z0685", "z0686", "z0687"}); // B16A of the EG, the EK and the del Sol
        add({6100, 5400}, {"h2crn", "h2mcn", "hcvrn", "z0204", "z0821", "h2scn", "z0213"});                                      // B16B
        add({4400, 3800}, {"h2ign", "hinsn", "h2ain", "hiasn"});                                                                // B18C, SiR-G and GS-R
        add({5800, 5100}, {"h2irn", "h2min", "hairn", "hinrn", "hiarn", "z0203", "z0688", "z0689", "z0750", "h2sin", "z0839"});   // B18C, Type R
        add({5900, 5100}, {"h2s2n", "z0480", "z0515", "z0523", "z0524", "z0645", "z0690", "z0801", "h2msn", "h2ssn", "z0531", "z0372", "z0905", "z1039"}); // F20C
        add({5200, 4600}, {"h28cn", "h28wn", "h2acn", "h2arn", "h2man", "h2mpn", "h2mwn", "h2prn", "h2psn", "hpnen", "hpnvn", "hprvn", "hacsn", "hacwn",
                           "z0071", "z0134", "z0371", "z0415", "z0828", "z0866"});                                              // F20B, H22A, H23A
        add({5800, 4900}, {"z0289", "z0414", "z0670", "z0822", "z0844"});                                                       // K20A
        add({5800, 5200}, {"hnann", "hnasn", "hnsbn", "hnsnn", "hnsrn", "hnssn", "hnsxn", "hnarn", "h2a0n", "h2a2n", "z0068", "z0293", "z0370", "z0396",
                           "z0417", "z0823", "z0824", "z0825", "z0826", "z0827", "z0899", "z0900", "z0901", "z0902", "z0903", "z0928", "z1026"}); // C30A, C32B
        name = "MIVEC";
        add({5500, 5000}, {"m2min", "m2m7n", "m2man", "mmgon", "mmgrn", "z0353"});                                               // 4G92
        add({5500, 5000}, {"mfton", "mftnn", "mftxn", "z0051", "z0882", "z0883", "z0884", "z0885"});                             // 6A12 of the FTO GPX; the GR has none
        name = "VVL";
        add({5700, 5100}, {"n2pwn", "n2p2n", "z0996"});                                                                         // SR20VE
        add({5900, 5300}, {"n2pvn", "n2snn"});                                                                                  // SR16VE
        add({6300, 5700}, {"n2p1n"});                                                                                           // SR16VE N1
        name = "VVTL-i";
        add({6200, 5400}, {"t2cyn", "t2cen", "t2cmn", "z0436", "z0193", "z0222", "z0085", "z0070", "z0586", "z0830"});           // 2ZZ-GE

        kind = Kind::kSwitch, name = "VTC";
        add({5700, 5400}, {"n2skn", "n2sxn", "n2sqn", "n2syn", "z0512", "z0526", "z0835", "z0921", "z0922", "z0923"});           // SR20DE and SR20DET of the S14 and the S15
        add({4500, 4800}, {"n234n", "nt33n", "n2s4n", "n284n", "z0726"});                                                       // RB25DET
        name = "VVT";
        add({6200, 5900}, {"t2lvn", "t2trn", "tlevn", "ttrnn", "z0112", "z0113"});                                              // 4A-GE 20V
        name = "Variator"; // Twin Spark is the two plugs of every cylinder; this is the "variatore di fase" on the intake cam of the 16V
        add({5000, 4700}, {"ia45n", "ia55n", "ia56n", "ia66n", "iag6n", "iaspn", "z0022"});                                     // Alfa 2.0 Twin Spark 16V

        kind = Kind::kSmooth, name = "VANOS";
        add({}, {"gb0cn", "gb28n", "gbc3n", "gbc8n", "z0281", "z0653", "z0654", "z0655", "z0674", "z0812", "z0865",
                 "zbc3n", "zbc3r", "zbc3s", "zbc5n", "zbc5r", "zbd0n", "zbd3n", "zbd5n", "zbd8n", "zbh5n", "zbj5n", "zbm3n", "zbm5n"});
        name = "VVT-i";
        add({}, {"t291n", "z1049", "t292n", "t2isn", "z0464", "z0466", "z0035", "t2msn", "t2mtn", "z1047", "z1048", "t2vzn", "z0741", "z0197", "z0232", "z0966",
                 "tsprn", "t2srn", "t2ssn", "z0082", "z0534", "tchsn", "tchvn", "t2x3n", "tsoan", "z1035", "t2a3n", "t2s3n", "z1032", "z1033", "t2o3n", "t2lgn", "t2lsn", "z0469"});
        name = "VTC";
        add({}, {"z0185", "z0278", "z1053", "z0868", "z0881", "z0980", "z0458", "z0855", "z0527", "z0715"});                      // the VQ of the Z33 and the V35
        name = "AVCS";
        add({}, {"z0456", "z0057", "z0058", "z0778", "z0932", "z0118", "z0119", "z0358", "z0359", "z0125", "z0126"});
        name = "VVC";
        add({}, {"bmmgn", "io11n", "z0880"});                                                                                   // Rover K 1.8
        name = "VCT";
        add({}, {"efpun", "z0964", "z0658"});
        name = "VVT";
        add({}, {"z0642", "z1058", "z0858", "iiban", "z0349", "z0038", "z0961", "bjk8n", "gaa4n", "z0364", "z0383", "z0959", "z0856", "zvg6n", "z0947"});

        kind = Kind::kWindow, name = "VANOS";
        add({}, {"gb2cn", "gb52n", "zbe8n", "zbe8r", "zbf8n", "zbf8r", "zbtdn"});                                               // M52 of the E36 and the first E39: on the intake cam only
        name = "VTC";
        add({}, {"nax3n", "naxsn", "naxvn", "nzx2n", "nzxvn", "n2rtn", "n2stn", "n2zrn", "n2zsn", "z0025", "z0557", "z0864"});    // VG30DE and VG30DETT
        name = "VarioCam";
        add({}, {"z0189", "z0322"});                                                                                            // RUF, engines of the 996
        return m;
    }();
    const auto found = cars.find(carId);
    return found == cars.end() ? Engine{} : found->second;
}

bool Mark(const CarParamTables& tables, CarConfig& config) {
    if (Marked(config) || EngineOf(tables.RowAs<EngineRow>(kTableEngine, config.engine).carId).kind == Kind::kNone) return false;
    config.flags |= kMark;
    return true;
}

int ChangeoverOf(const CarParamTables& tables, const CarConfig& config) {
    const Engine engine = EngineOf(tables.RowAs<EngineRow>(kTableEngine, config.engine).carId);
    if (engine.kind != Kind::kLift) return 0;
    if (!Marked(config)) return engine.factory;
    const dyno::Parts parts = DynoPartsOf(tables, config);
    return dyno::Changeover(parts, dyno::RunningMap(config, parts));
}

} // namespace gt2::vtec
