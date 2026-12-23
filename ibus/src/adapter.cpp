#include "adapter.hpp"

namespace punto::ibus {

Adapter::Adapter(Host& host) : host_(host), queue_(host), controller_(*this) {}
bool Adapter::key(Layout, const RawKey&) { static_cast<void>(host_); return false; }
void Adapter::focus_in(Layout, const FieldInfo&) {}
void Adapter::focus_out() {}
void Adapter::reset() {}
void Adapter::purpose(Purpose) {}
void Adapter::capabilities(bool) {}
void Adapter::reported(const Report&) {}
void Adapter::timer_expired(Timer) {}
void Adapter::wait_expired() {}
void Adapter::switch_expired() {}
void Adapter::set_enabled(bool) {}
void Adapter::set_program(const std::string&) {}
void Adapter::set_primary(const std::string&) {}
void Adapter::extension_gone() {}
void Adapter::commit(const FieldId&, const std::string&) {}
void Adapter::erase(const FieldId&, std::size_t) {}
void Adapter::tap_control(const FieldId&) {}
void Adapter::switch_layout(const FieldId&, Layout) {}
void Adapter::start_timer(Timer, std::chrono::microseconds) {}
void Adapter::stop_timer(Timer) {}
void Adapter::clear_primary() {}
bool Adapter::exists(const FieldId&) { return false; }
std::string Adapter::program(const FieldId&) { return {}; }
bool Adapter::password(const FieldId&) { return false; }
std::optional<Report> Adapter::report(const FieldId&) { return std::nullopt; }
std::string Adapter::primary(const FieldId&) { return {}; }
std::optional<Layout> Adapter::layout(const FieldId&) { return std::nullopt; }
std::string Adapter::decimal_separator() { return "."; }

}  // namespace punto::ibus
