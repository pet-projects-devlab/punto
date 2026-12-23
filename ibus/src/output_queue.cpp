#include "output_queue.hpp"

namespace punto::ibus {

OutputQueue::OutputQueue(OutputSink& sink) : sink_(sink) {}
void OutputQueue::focus_in(EraseWay) {}
void OutputQueue::set_way(EraseWay) {}
void OutputQueue::focus_out() {}
void OutputQueue::erase(std::size_t, std::chrono::milliseconds) {}
void OutputQueue::commit(const std::string&) {}
bool OutputQueue::hold(const RawKey&) { return false; }
void OutputQueue::reported(const Report&) {}
void OutputQueue::wait_expired() {}
void OutputQueue::pause(bool) {}
bool OutputQueue::idle() const { return true; }
std::optional<std::chrono::steady_clock::time_point> OutputQueue::last_output() const {
    static_cast<void>(sink_);
    return std::nullopt;
}

}  // namespace punto::ibus
