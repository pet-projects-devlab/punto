#include "program_title.hpp"
#include "fakes.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace punto::tray;
using namespace punto::tray::test;

namespace {

std::string title(const char* program, Language language = Language::English) {
    return program_title(QString::fromUtf8(program), language).toStdString();
}

}  // namespace

TEST_CASE("Name from the application menu entry") {
    const AppMenu menu;
    REQUIRE(menu.add(QStringLiteral("org.example.editor"),
                     "# comment\n[Desktop Entry]\nType=Application\nName[ru]=Редактор\nName[de]=Bearbeiter\n"
                     "Name = Editor\n\n[Desktop Action new]\nName=New window\nName[ru]=Новое окно\n"));
    REQUIRE(menu.add(QStringLiteral("plain"), "[Desktop Entry]\nName=Plain\n[Desktop Action new]\nName[ru]=Новое\n"));
    CHECK(title("org.example.editor") == "Editor");
    CHECK(title("org.example.editor", Language::Russian) == "Редактор");
    CHECK(title("plain", Language::Russian) == "Plain");
}

TEST_CASE("Program without a menu entry") {
    const AppMenu menu;
    REQUIRE(menu.add(QStringLiteral("nameless"), "[Desktop Entry]\nType=Application\n"));
    CHECK(title("org.example.tool") == "tool");
    CHECK(title("soffice.bin") == "soffice.bin");
    CHECK(title("org..tool") == "org..tool");
    CHECK(title("nameless") == "nameless");
}

TEST_CASE("Slash in a program name is not looked up") {
    const AppMenu menu;
    REQUIRE(menu.add(QStringLiteral("sub/app"), "[Desktop Entry]\nName=Found\n"));
    CHECK(title("sub/app") == "sub/app");
}
