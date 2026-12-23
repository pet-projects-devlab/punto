#include <punto/controller.hpp>

namespace punto {

Controller::Controller(Port& port) : port_(port) {}

void Controller::configure(Settings) {}

bool Controller::press(const FieldId&, const KeyPress&) {
    return false;
}

void Controller::release(const Modifiers&) {}

void Controller::typed(const FieldId&, const KeyInput&) {}

void Controller::committed(const FieldId&, const std::string&) {}

void Controller::focus_in(const FieldId&) {}

void Controller::focus_out(const FieldId&) {}

void Controller::reset() {}

void Controller::reported(const FieldId&) {}

void Controller::timer_expired(Timer) {}

const std::string& Controller::last_program() const {
    return last_program_;
}

}  // namespace punto
