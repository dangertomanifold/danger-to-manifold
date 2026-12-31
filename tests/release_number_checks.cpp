// The release number on the disc picker and the title (tools/gt2game/release_number.h).
#include "../tools/gt2game/release_number.h"
#include <cstdio>

int main() {
    using gt2game::ReleaseNumber;
    int failures = 0;
    auto check = [&](const std::string& got, const char* want, const char* what) {
        if (got != want) { std::printf("FAILED: %s: '%s', not '%s'\n", what, got.c_str(), want); ++failures; }
    };
    const char* exe = "C:\\Users\\a-1\\GT2 Data\\mody\\gt2game-hamownia-141.exe";
    check(ReleaseNumber("GRAJ-HAMOWNIA-144", exe), "144", "the .bat comes first");
    check(ReleaseNumber("1.0", exe), "1.0", "the launcher's version");
    check(ReleaseNumber("1.1-beta.1", exe), "1.1-beta.1", "a beta from the launcher");
    check(ReleaseNumber(nullptr, exe), "141", "an older .bat: the program's name");
    check(ReleaseNumber("", "gt2game-hamownia-141.exe"), "141", "an empty variable");
    check(ReleaseNumber("GRAJ", exe), "141", "a renamed .bat");
    check(ReleaseNumber("GRAJ-HAMOWNIA-144 - Copy", exe), "141", "a copied .bat");
    check(ReleaseNumber(nullptr, "C:\\GT-2\\gt2game.exe"), "", "digits of a folder do not count");
    check(ReleaseNumber(nullptr, "gt2game-mod.exe"), "", "no number");
    check(ReleaseNumber(nullptr, nullptr), "", "nothing known");
    std::printf(failures ? "release number: %d failure(s)\n" : "release number: ok\n", failures);
    return failures != 0;
}
