// Stand-in for the Fcitx5 clipboard module in the in-process tests: holds the primary selection that a
// test sets and the addon under test reads and clears.

#include <clipboard_public.h>

#include <fcitx/addonfactory.h>
#include <fcitx/addoninstance.h>
#include <fcitx/addonmanager.h>

#include <string>

namespace {

// The macro derives the exported names from the class name, so it is the name of the real module.
class Clipboard : public fcitx::AddonInstance {
public:
    std::string primary(const fcitx::InputContext* /*ic*/) const { return primary_; }
    void setPrimary(const std::string& /*name*/, const std::string& text) { primary_ = text; }

private:
    FCITX_ADDON_EXPORT_FUNCTION(Clipboard, primary);
    FCITX_ADDON_EXPORT_FUNCTION(Clipboard, setPrimary);

    std::string primary_;
};

class ClipboardFactory : public fcitx::AddonFactory {
public:
    fcitx::AddonInstance* create(fcitx::AddonManager* /*manager*/) override { return new Clipboard; }
};

}  // namespace

FCITX_ADDON_FACTORY(ClipboardFactory)
