#pragma once

#include <gio/gio.h>
#include <ibus.h>

#include <chrono>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace punto::ibus::test {

// The connection to the ibus-daemon of the test run.
IBusBus* bus();

// Makes the engine active in the focused context; false when that fails.
bool activate(const std::string& engine);
std::string active_engine();

// Runs the main loop until `done` holds; false after `limit`.
bool run_until(const std::function<bool()>& done, std::chrono::milliseconds limit = std::chrono::seconds(3));
void run_for(std::chrono::milliseconds time);

// An application with one text field, connected through an input context with the client name `name`. Text
// committed by the engine is inserted at once; forwarded keys are handled `delay` later, as in a busy Wayland
// application, and after each of them the field reports its text.
class Client {
public:
    enum class Reports { All, None };

    explicit Client(const std::string& name, std::chrono::milliseconds delay = {}, Reports reports = Reports::All);
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    // The context gets the focus for a field that holds `field_text`.
    void focus_in(const std::string& field_text = {});
    void focus_out();
    void purpose(IBusInputPurpose purpose);
    // Selects the last `count` characters, as Shift and arrows do; the next text replaces them.
    void select(std::size_t count);

    // A press and a release; true when both passed. A passed press is handled at once.
    bool tap(std::uint32_t keyval, std::uint32_t state = 0);
    // One event, `state` with the release bit; true when it passed.
    bool key(std::uint32_t keyval, std::uint32_t state);
    // True when all keys passed.
    bool type(const std::string& ascii);
    // True when the press and the release of Pause were consumed.
    bool hotkey();

    // The application asked to have its text deleted: never allowed for the client gnome-shell.
    [[nodiscard]] int deletions() const { return deletions_; }
    // Texts committed by the engine since the last focus-in.
    [[nodiscard]] const std::vector<std::string>& commits() const { return commits_; }

    std::string text;

private:
    static void on_commit(IBusInputContext*, IBusText* text, Client* self);
    static void on_forward(IBusInputContext*, guint keyval, guint keycode, guint state, Client* self);
    static void on_delete(IBusInputContext*, gint offset, guint count, Client* self);
    static gboolean on_delayed(gpointer data);

    void handle(std::uint32_t keyval);
    void backspace();
    void drop_selection();
    void report();

    IBusInputContext* context_;
    std::chrono::milliseconds delay_;
    Reports reports_;
    std::size_t selected_ = 0;
    int deletions_ = 0;
    std::vector<std::string> commits_;
    std::vector<std::uint32_t> delayed_;
    std::vector<guint> sources_;
};

// A program on the session bus that calls the engine, as the Shell extension does.
class Caller {
public:
    Caller();
    virtual ~Caller() { leave(); }
    Caller(const Caller&) = delete;
    Caller& operator=(const Caller&) = delete;

    void leave();
    // Name of the error of the call, empty when it succeeded.
    std::string call(const char* method, const char* argument = nullptr);
    // Answers a request for the primary selection, which changed just now.
    std::string answer(std::uint32_t request, const std::string& selection);
    // Process of the engine program; 0 while it does not have its name.
    GPid engine_process();

    // What the engine asked for, one list for each signal.
    std::vector<std::string> switches;
    std::vector<std::uint32_t> reads;
    std::vector<std::string> refusals;

protected:
    virtual void asked_for(const std::string&) {}

private:
    static void on_signal(GDBusConnection*, const gchar*, const gchar*, const gchar*, const gchar* signal,
                          GVariant* arguments, gpointer data);
    std::string call(const char* name, const char* path, const char* interface, const char* method,
                     GVariant* arguments, guint32* result);

    GDBusConnection* connection_;
};

// The attached Shell extension, which activates the engines it is asked for. The engine program must run already.
class Extension : public Caller {
public:
    Extension();

private:
    void asked_for(const std::string& engine) override;
};

}  // namespace punto::ibus::test
