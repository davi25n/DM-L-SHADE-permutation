#include "style.hh"

#include <string>
#include <vector>
#include <sstream>     // ostringstream
#include <fstream>     // ofstream
#include <iomanip>     // fixed, setprecision
#include <iostream>    // cerr
#include <cerrno>      // errno, EINTR
#include <cstring>     // strerror
#include <fcntl.h>     // open, O_WRONLY, O_APPEND
#include <sys/file.h>  // flock
#include <unistd.h>    // write, close

using namespace std;


// "Ta001_2.txt" or "sub/Ta001_2.txt" -> "Ta001_2"
string base_name(const string &file_name) {
  size_t slash = file_name.find_last_of('/');
  string name = (slash == string::npos) ? file_name : file_name.substr(slash + 1);
  size_t dot = name.find_last_of('.');
  return (dot == string::npos || dot == 0) ? name : name.substr(0, dot);
}

// splits an instance base name into the results columns nome_arquivo and seed:
// the seed is the second "_" separated piece, and nome_arquivo is the name without it
//   "Ta001_2"    -> nome "Ta001",    seed "2"
//   "I_3_10_4_1" -> nome "I_10_4_1", seed "3"
//   "VFR10_5_1_Gap" -> nome "VFR10_5_1_Gap", seed "" (VFR instances have no seed in the name)
// returns false if the name does not follow this pattern (no "_" or a non-numeric seed)
bool split_instance_name(const string &base, string &name, string &seed) {
  if (base.compare(0, 3, "VFR") == 0) {
    name = base;
    seed = "";
    return true;
  }
  size_t first = base.find('_');
  if (first == string::npos) return false;
  size_t second = base.find('_', first + 1);
  seed = base.substr(first + 1, second == string::npos ? string::npos : second - first - 1);
  if (seed.empty() || seed.find_first_not_of("0123456789") != string::npos) return false;
  name = base.substr(0, first) + (second == string::npos ? "" : base.substr(second));
  return true;
}

// appends `text` to the end of an existing file, safe with many processes writing the same file:
// the file is opened with O_APPEND (every write goes to the current end) and locked with flock(),
// so only one process writes at a time. flock() without LOCK_NB WAITS while another process holds
// the lock (microseconds: a line is ~100 bytes), so a line is never skipped because of the lock.
// If the file system does not support flock, it warns and writes anyway (a single short append rarely mixes).
// Returns false only on a real error (file removed, no permission, disk full); errno tells which.
bool append_line_locked(const string &path, const string &text) {
  int fd = open(path.c_str(), O_WRONLY | O_APPEND);  // no O_CREAT: the file must already exist
  if (fd < 0) return false;

  bool locked = flock(fd, LOCK_EX) == 0;
  if (!locked)
    cerr << "Warning: could not lock '" << path << "' (" << strerror(errno) << "); writing without lock." << endl;

  bool ok = true;
  size_t written = 0;
  while (written < text.size()) {
    ssize_t n = write(fd, text.data() + written, text.size() - written);
    if (n < 0) {
      if (errno == EINTR) continue;  // interrupted by a signal before writing: try again
      ok = false;
      break;
    }
    written += n;
  }

  int saved_errno = errno;  // keeps the write error for the caller's message
  if (locked) flock(fd, LOCK_UN);
  if (close(fd) != 0 && ok) { ok = false; saved_errno = errno; }
  errno = saved_errno;
  return ok;
}

// creates `path` with its header line if it does not exist yet. O_EXCL makes only one of several jobs
// started at the same time create it (the others get EEXIST and leave it as it is).
// Returns false only if the header could not be written; errno tells why
bool create_with_header(const string &path, const string &header) {
  int fd = open(path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);
  if (fd < 0) return true;  // already exists (or cannot be created: the access() check of the caller reports it)
  bool ok = write(fd, header.data(), header.size()) == (ssize_t)header.size();
  if (close(fd) != 0) ok = false;
  return ok;
}

// writes `text` as the whole content of `path` (created or overwritten). Returns false on an error
bool write_line_file(const string &path, const string &text) {
  std::ofstream file(path);
  file << text;
  file.close();
  return (bool)file;
}

// fixed notation, decimal point, one decimal place: 14062.6 -> "14062.6", 1278 -> "1278.0"
// (the mean of 5 integer values has at most one decimal place, so nothing is rounded away)
string format_value(double value) {
  std::ostringstream ss;
  ss << std::fixed << std::setprecision(1) << value;
  return ss.str();
}

const vector<string> ALL_OBJECTIVES = {"Makespan", "Tardiness", "TMAX", "Completion"};

// true if `name` is one of ALL_OBJECTIVES (tells "--i <objective> <instance>" from "--i <instance>")
bool is_objective(const string &name) {
  for (const string &objective : ALL_OBJECTIVES)
    if (objective == name) return true;
  return false;
}