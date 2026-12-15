// Remembers which nodes report an ERROR on /diagnostics, so mode_manager knows whether a
// fault's cause is still there. Each status is kept by its name, so a node that reports
// OK again clears its own ERROR. Operating modes design, section 7.

#ifndef LUNA_MODES__DIAGNOSTIC_FAULTS_HPP_
#define LUNA_MODES__DIAGNOSTIC_FAULTS_HPP_

#include <map>
#include <string>

namespace luna_modes
{

class DiagnosticFaults
{
public:
  // Record the latest status a node reported under this name.
  void update(const std::string & name, bool is_error, const std::string & message);

  // "name: message" of one status still in ERROR, or an empty string if none is.
  std::string active() const;

private:
  // Name to message, for the statuses whose latest report is an ERROR.
  std::map<std::string, std::string> errors_;
};

}  // namespace luna_modes

#endif  // LUNA_MODES__DIAGNOSTIC_FAULTS_HPP_
