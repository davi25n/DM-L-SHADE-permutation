#ifndef STYLE_HH
#define STYLE_HH

#include <string>
#include <vector>

// helpers of main.cc: instance names and the results files (defined in style.cc)
std::string base_name(const std::string &file_name);
bool split_instance_name(const std::string &base, std::string &name, std::string &seed);
bool append_line_locked(const std::string &path, const std::string &text);
bool create_with_header(const std::string &path, const std::string &header);
bool write_line_file(const std::string &path, const std::string &text);
std::string format_value(double value);
// flowshop objectives, in the order run by "--i <instance>" (also the column order of the results line)
extern const std::vector<std::string> ALL_OBJECTIVES;
bool is_objective(const std::string &name);

#endif
