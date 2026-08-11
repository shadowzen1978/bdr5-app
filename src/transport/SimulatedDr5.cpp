#include "transport/SimulatedDr5.h"

namespace bdr5::transport {

std::vector<protocol::Message> SimulatedDr5::makePanelBulkDump() const
{
    return protocol::makeFullDumpMessages(image_, wireDeviceId_);
}

} // namespace bdr5::transport

