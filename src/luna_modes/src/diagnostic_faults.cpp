#include "luna_modes/diagnostic_faults.hpp"

#include <string>

namespace luna_modes
{

void DiagnosticFaults::update(const std::string & name, bool is_error, const std::string & message)
{
  if (is_error) {
    errors_[name] = message;
  } else {
    errors_.erase(name);
  }
}

std::string DiagnosticFaults::active() const
{
  if (errors_.empty()) {
    return "";
  }
  // std::map keeps its keys sorted, so the same errors always give the same answer.
  const auto & [name, message] = *errors_.begin();
  return name + ": " + message;
}

}  // namespace luna_modes
