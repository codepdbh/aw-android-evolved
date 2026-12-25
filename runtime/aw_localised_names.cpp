// Localised fastfiles that carry another language's name, in Advanced
// Warfare's multiplayer.
//
// Copies of the game exist whose language files were renamed to English
// (english/eng_common_mp.ff was spanish/spa_common_mp.ff), so that a console
// or a port that asks for English finds them. The campaign's are unsigned and
// load. The multiplayer's are signed under the name they were made with, and
// the title refuses one whose name is not the one it asked for: it reports a
// dirty disc and leaves, a few seconds in, with the logo on the screen.
//
// Only the three letters of the language may differ here. The hash and the
// signature are the title's own to check, as before: a file that was changed
// is still refused, and so is a fastfile that is not the one asked for.
#include <ppc_recomp_shared.h>
#include "title.h"
#include "guest.h"
#include "log.h"

#include <atomic>
#include <cstring>

#ifdef T_DB_CheckSignedHeader
namespace
{
    constexpr size_t kNameSize = 32;    // what the title compares at most
    constexpr uint32_t kNameInBlock = 300;

    bool IsLocalised(const char* name)
    {
        static const char* const kLanguages[] = { "eng_", "bri_", "fra_", "ger_", "deu_", "ita_", "spa_", "sna_", "rus_",
                                                  "pol_", "kor_", "tai_", "jpn_", "chi_", "tha_", "cze_", "por_", "ara_" };
        for (const char* language : kLanguages)
            if (std::strncmp(name, language, 4) == 0) return true;
        return false;
    }
}

GUEST_HOOK(T_DB_CheckSignedHeader)
{
    char* asked = GuestPtr<char>(T_DATA_FastfileName);
    const char* signedName = GuestPtr<const char>(ctx.r3.u32 + kNameInBlock);
    char kept[4];
    std::memcpy(kept, asked, sizeof kept);
    const bool renamed = std::memcmp(kept, signedName, sizeof kept) != 0 && IsLocalised(asked) &&
                         IsLocalised(signedName) && std::strncmp(asked + 4, signedName + 4, kNameSize - 4) == 0;
    if (renamed)
    {
        static std::atomic<bool> said{ false };
        if (!said.exchange(true, std::memory_order_relaxed))
            LOGI("fastfiles: %.32s was made as %.32s: this copy's language files were renamed, and are taken as they are",
                 asked, signedName);
        std::memcpy(asked, signedName, sizeof kept);
    }
    GUEST_ORIG(T_DB_CheckSignedHeader)(ctx, base);
    if (renamed) std::memcpy(asked, kept, sizeof kept);
}
#endif
