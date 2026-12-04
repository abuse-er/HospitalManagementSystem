#include "AppointmentRequest.h"
#include "TableFormat.h"

#include <ostream>

namespace clinic {

std::ostream& operator<<(std::ostream& out, const AppointmentRequest& request) {
    const char* status = "отклонена";
    if (request.status == RequestStatus::Pending) status = "ожидает";
    else if (request.status == RequestStatus::Approved) status = "подтверждена";

    writeTableCell(out, request.id, 5); out << " | ";
    writeTableCell(out, request.patientId, 10); out << " | ";
    writeTableCell(out, request.doctorId, 10); out << " | ";
    writeTableCell(out, request.dateTime.toDateTimeString(), 16); out << " | ";
    out << status;
    return out;
}

}
