// Test input method addon for the in-process tests: lists `keyboard-us`, `keyboard-ru` and
// `punto-test-other` (standing in for the real keyboard addon, which cannot be loaded in-process),
// consumes nothing except the key `x`, for which it commits `gh` and filters the key.

#include <fcitx-utils/key.h>
#include <fcitx/addonfactory.h>
#include <fcitx/addonmanager.h>
#include <fcitx/event.h>
#include <fcitx/inputcontext.h>
#include <fcitx/inputmethodengine.h>
#include <fcitx/inputmethodentry.h>

#include <vector>

namespace {

class PuntoTestIM : public fcitx::InputMethodEngine {
public:
    std::vector<fcitx::InputMethodEntry> listInputMethods() override {
        std::vector<fcitx::InputMethodEntry> entries;
        entries.emplace_back("keyboard-us", "Test US", "en", "puntotestim");
        entries.emplace_back("keyboard-ru", "Test RU", "ru", "puntotestim");
        entries.emplace_back("punto-test-other", "Test other", "", "puntotestim");
        return entries;
    }

    void keyEvent(const fcitx::InputMethodEntry& /*entry*/, fcitx::KeyEvent& keyEvent) override {
        if (!keyEvent.isRelease() && keyEvent.key().check(fcitx::Key(FcitxKey_x))) {
            keyEvent.inputContext()->commitString("gh");
            keyEvent.filterAndAccept();
        }
    }
};

class PuntoTestIMFactory : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance* create(fcitx::AddonManager* /*manager*/) override { return new PuntoTestIM; }
};

}  // namespace

FCITX_ADDON_FACTORY(PuntoTestIMFactory)
