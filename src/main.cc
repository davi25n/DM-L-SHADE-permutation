/*
  L-SHADE implemented by C++ for Special Session & Competition on Real-Parameter Single Objective Optimization at CEC-2014
  See the details of L-SHADE in the following paper:

  * Ryoji Tanabe and Alex Fukunaga: Improving the Search Performance of SHADE Using Linear Population Size Reduction,  Proc. IEEE Congress on Evolutionary Computation (CEC-2014), Beijing, July, 2014.

  Version: 1.1  Date: 9/Jun/2014
  Written by Ryoji Tanabe (rt.ryoji.tanabe [at] gmail.com)
*/
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>
#include "de.h"
#include "conversao.hpp"

#include <stdexcept>
#include <chrono>
#include <random>
#include <sstream>
#include <cerrno>
#include <unistd.h>
#include <fcntl.h>     // open, O_WRONLY, O_APPEND
#include <sys/file.h>  // flock
#include <sys/stat.h>  // mkdir

double *OShift,*M,*y,*z,*x_bound;
int ini_flag=0,n_flag,func_flag,*SS;

int g_function_number;
int g_problem_size;
unsigned int g_max_num_evaluations;
bool g_use_time_limit = false;
double g_max_time_ms = 0;
// time factor f (ms) of the flowshop stopping criterion n_jobs * n_machines * f
const double TIME_FACTOR_MS = 90.0;

const int MAX_JOBS = 500;
unsigned int n_jobs;
unsigned int n_machines;
unsigned int jobs[MAX_JOBS];// Array to store the maximum time for each job


int g_pop_size;
double g_arc_rate;
int g_memory_size;
double g_p_best_rate;
FlowShop::FlowShopEngine *g_flowshop_engine = nullptr;
// flowshop objective currently being optimized: Makespan, Tardiness, LMAX or Completion
string g_objective;
unsigned long long g_objective_calls = 0;

void cleanup_binary_func();

// objectives run by "--i <instance>", in this order (also the column order of the results line)
static const vector<string> ALL_OBJECTIVES = {"Makespan", "Tardiness", "LMAX", "Completion"};
static const string RESULTS_DIR = "resultados";
// single results file shared by all executions; must already exist with its header line
static const string RESULTS_FILE = "results.csv";

static bool is_objective(const string &name) {
  for (const string &objective : ALL_OBJECTIVES)
    if (objective == name) return true;
  return false;
}

// "Ta001_2.txt" or "sub/Ta001_2.txt" -> "Ta001_2"
static string base_name(const string &file_name) {
  size_t slash = file_name.find_last_of('/');
  string name = (slash == string::npos) ? file_name : file_name.substr(slash + 1);
  size_t dot = name.find_last_of('.');
  return (dot == string::npos || dot == 0) ? name : name.substr(0, dot);
}

// splits an instance base name into the results columns nome_arquivo and seed:
// the seed is the second "_" separated piece, and nome_arquivo is the name without it
//   "Ta001_2"    -> nome "Ta001",    seed "2"
//   "I_3_10_4_1" -> nome "I_10_4_1", seed "3"
// returns false if the name does not follow this pattern (no "_" or a non-numeric seed)
static bool split_instance_name(const string &base, string &name, string &seed) {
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
static bool append_line_locked(const string &path, const string &text) {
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

// fixed notation, decimal point, one decimal place: 14062.6 -> "14062.6", 1278 -> "1278.0"
// (the mean of 5 integer values has at most one decimal place, so nothing is rounded away)
static string format_value(double value) {
  std::ostringstream ss;
  ss << std::fixed << std::setprecision(1) << value;
  return ss.str();
}

int main(int argc, char **argv) {
  string instance_path;
  string instance_name;
  // objectives run in this execution: one (--i <objective> <instance>) or all four (--i <instance>)
  vector<string> objectives;
  //number of runs
  int num_runs = 10;
    //dimension size. please select from 10, 30, 50, 100
  g_problem_size = 10;
  //available number of fitness evaluations
  g_max_num_evaluations = g_problem_size * 10000;

  // seed from the OS entropy source: parallel jobs started in the same second get different seeds
  srand(std::random_device{}());

  //L-SHADE parameters
  g_pop_size = (int)round(g_problem_size * 18);
  g_memory_size = 6;
  g_arc_rate = 2.6;
  g_p_best_rate = 0.11;

  // DM-L-SHADE parameters
  double elite_rate = 0.1;
  double clusters_rate = 0.1468;
  int mining_generation_step = 168;

  // Parse command-line arguments for function number
  int function_start = 1;
  int function_end = 31;
  // --partes: the results line goes to its own file resultados/partes/<instance>[_<objective>].csv
  // (no header, no lock), for jobs on several cluster nodes sharing /home by NFS; merge them afterwards
  bool separate_file = false;

  for (int i = 1; i < argc; i++) {
    if (strcmp(argv[i], "--partes") == 0) {
      separate_file = true;
    }
    else if (strcmp(argv[i], "--f") == 0 && i + 1 < argc) {
      int func_num = atoi(argv[i + 1]);
      if (func_num >= 1 && func_num <= 31) {
        function_start = func_num;
        function_end = func_num;
      } else {
        cerr << "Invalid function number. Please use a value between 1 and 31." << endl;
        return 1;
      }
      break;
    }
    else if (strcmp(argv[i], "--i") == 0) {
      // --i <instance>              -> runs the four objectives, appends one line to resultados/results.csv
      // --i <objective> <instance>  -> runs one objective, appends one line to resultados/results_<objective>.csv
      if (i + 1 >= argc) {
        cerr << "Usage: " << argv[0] << " --i [Makespan|Tardiness|LMAX|Completion] <instance_file>" << endl;
        return 1;
      }
      if (is_objective(argv[i + 1])) {
        if (i + 2 >= argc) {
          cerr << "Usage: " << argv[0] << " --i [Makespan|Tardiness|LMAX|Completion] <instance_file>" << endl;
          return 1;
        }
        objectives = {argv[i + 1]};
        instance_name = argv[i + 2];
        i += 2;
      } else {
        objectives = ALL_OBJECTIVES;
        instance_name = argv[i + 1];
        i += 1;
      }
      instance_path = "src/instancias/" + instance_name;
      function_start = 1;
      function_end = 1;
      break;
    }
  }
  if (instance_path.empty() && function_start != function_end) {
    cerr << "Error: No input file specified. Please use the --i option to provide an input file." << endl;
    return 1;
  }

  // empty -> nothing is saved (CEC mode --f)
  string results_path;
  // true -> results_path is resultados/results_<objective>.csv (line without the seed column)
  bool single_objective_file = false;
  // nome_arquivo and seed columns, taken from the instance file name
  string results_name, results_seed;
  FlowShop::InstanceData instance;
  if (!instance_path.empty()) {
    try {
      instance = FlowShop::FlowShopEngine::carregar_instancia_txt(instance_path);
      g_problem_size = instance.n_jobs;
      g_max_num_evaluations = (g_problem_size * 10000);// Numero de execuções
      g_use_time_limit = true;// criterio de parada por tempo: n * m * f (false -> numero de avaliacoes)
      g_max_time_ms = instance.n_jobs * instance.n_machines * TIME_FACTOR_MS;
      g_pop_size = (int)round(g_problem_size * 18);
      g_flowshop_engine = new FlowShop::FlowShopEngine(instance.n_jobs, instance.n_machines, instance.proc_times, instance.due_dates);
    } catch (const std::exception &error) {
      cerr << "Error loading instance: " << error.what() << endl;
      return 1;
    }

    // Tardiness and LMAX need due dates; instances without a 'Duedate' section (e.g. VFR) only allow
    // Makespan and Completion. In the four-objective mode they are skipped (empty columns in results.csv);
    // asking for one of them alone is an error, checked before the runs so no time is spent for nothing.
    if (instance.due_dates.empty() && objectives.size() == 1) {
      for (const string &objective : objectives) {
        if (objective == "Tardiness" || objective == "LMAX") {
          cerr << "Error: instance '" << instance_name << "' has no due dates; objective " << objective
               << " needs them (use Makespan or Completion)." << endl;
          delete g_flowshop_engine;
          return 1;
        }
      }
    }

    // Both checks run before the runs, so a job does not spend its whole time limit and then fail to save.
    // VFR instances (VFR<n>_<m>_<k>_Gap) have no seed in the name: full name, empty seed column
    if (base_name(instance_name).compare(0, 3, "VFR") == 0) {
      results_name = base_name(instance_name);
      results_seed = "";
    } else if (!split_instance_name(base_name(instance_name), results_name, results_seed)) {
      cerr << "Error: instance name '" << instance_name
           << "' does not follow <name>_<seed>... (e.g. Ta001_2.txt, I_3_10_4_1.txt)." << endl;
      delete g_flowshop_engine;
      return 1;
    }
    if (separate_file) {
      // --partes: resultados/partes/<instance>.csv (four objectives) or <instance>_<objective>.csv (one),
      // one line without header, overwritten on a rerun. Same columns as results.csv / results_<objective>.csv
      string parts_dir = RESULTS_DIR + "/partes";
      mkdir(RESULTS_DIR.c_str(), 0755);
      mkdir(parts_dir.c_str(), 0755);
      if (access(parts_dir.c_str(), W_OK) != 0) {
        cerr << "Error: folder '" << parts_dir << "/' does not exist or is not writable." << endl;
        delete g_flowshop_engine;
        return 1;
      }
      single_objective_file = (objectives.size() == 1);
      results_path = parts_dir + "/" + base_name(instance_name)
                   + (single_objective_file ? "_" + objectives[0] : "") + ".csv";
    } else if (objectives.size() == 1) {
      // one objective (--i <objective> <instance>): one line appended to resultados/results_<objective>.csv.
      // If the file does not exist it is created with its header line; O_EXCL makes only one of
      // several jobs started at the same time create it (the others get EEXIST and just append).
      results_path = RESULTS_DIR + "/results_" + objectives[0] + ".csv";
      single_objective_file = true;
      mkdir(RESULTS_DIR.c_str(), 0755);
      int fd = open(results_path.c_str(), O_WRONLY | O_CREAT | O_EXCL, 0644);
      if (fd >= 0) {
        const string header = "arquivo,n_jobs,n_machines,media,melhor,chamadas\n";
        bool ok = write(fd, header.data(), header.size()) == (ssize_t)header.size();
        if (close(fd) != 0) ok = false;
        if (!ok) {
          cerr << "Error: could not write the header of '" << results_path << "': " << strerror(errno) << endl;
          delete g_flowshop_engine;
          return 1;
        }
      }
      if (access(results_path.c_str(), W_OK) != 0) {
        cerr << "Error: '" << results_path << "' is not writable." << endl;
        delete g_flowshop_engine;
        return 1;
      }
    } else {
      // four objectives (--i <instance>): one line appended to resultados/results.csv
      results_path = RESULTS_DIR + "/" + RESULTS_FILE;
      // the file (with its header line) is created by the user; it is never created here
      if (access(results_path.c_str(), W_OK) != 0) {
        cerr << "Error: '" << results_path << "' does not exist or is not writable." << endl;
        delete g_flowshop_engine;
        return 1;
      }
    }
  } else {
    // CEC mode (--f): one pass, nothing is saved
    objectives = {""};
  }

  if (function_start == function_end) {
    g_function_number = function_start;
    string label = instance_path.empty() ? "F" + std::to_string(g_function_number) : base_name(instance_name);
    // results line (same columns as the header of results.csv):
    // nome_arquivo,n_jobs,n_machines,seed, then mean,best for each objective in the order of ALL_OBJECTIVES
    // the per-objective file (resultados/results_<objective>.csv) has no seed column
    string results_line = results_name + "," + std::to_string(instance.n_jobs) + ","
                        + std::to_string(instance.n_machines)
                        + (single_objective_file ? "" : "," + results_seed);

    for (const string &objective : objectives) {
      // four-objective mode on an instance without due dates: Tardiness and LMAX are not run,
      // their mean,best,calls columns stay empty so the line still matches the results.csv header
      if (instance.due_dates.empty() && !instance_path.empty()
          && (objective == "Tardiness" || objective == "LMAX")) {
        results_line += ",,,";
        cout << label << " " << objective << ": ignorado (instancia sem due dates)" << endl;
        continue;
      }
      g_objective = objective;
      g_objective_calls = 0;  // total calls of this objective over its num_runs runs
      vector<Fitness> bsf_fitness_array(num_runs);
      auto objective_start = std::chrono::steady_clock::now();

      for (int j = 0; j < num_runs; j++) {
        //searchAlgorithm *alg = new LSHADE();
        int max_elite_size = std::round(elite_rate * g_pop_size);
        int number_of_patterns = std::round(clusters_rate * max_elite_size);
        searchAlgorithm *alg = new DMLSHADE(max_elite_size, number_of_patterns, mining_generation_step);
        bsf_fitness_array[j] = alg->run();
        delete alg;  // frees the algorithm object of this run (its memory is freed at the end of run())
      }

      Fitness mean_bsf_fitness = 0;
      for (int j = 0; j < num_runs; j++) mean_bsf_fitness += bsf_fitness_array[j];
      mean_bsf_fitness /= num_runs;
      Fitness best_bsf_fitness = bsf_fitness_array[0];
      for (int j = 1; j < num_runs; j++) best_bsf_fitness = min(best_bsf_fitness, bsf_fitness_array[j]);
      double objective_time = std::chrono::duration<double>(std::chrono::steady_clock::now() - objective_start).count();

      // mean number of objective function calls per run
      double mean_objective_calls = (double)g_objective_calls / num_runs;

      results_line += "," + format_value(mean_bsf_fitness) + "," + format_value(best_bsf_fitness)
                    + "," + format_value(mean_objective_calls);
      cout << label << (objective.empty() ? "" : " " + objective) << ": medio " << format_value(mean_bsf_fitness)
           << " melhor " << format_value(best_bsf_fitness) << " chamadas " << format_value(mean_objective_calls)
           << " (" << format_value(objective_time)
           << " s)" << endl;
    }

    // --partes: the line is the whole content of its own file (overwritten on a rerun)
    if (separate_file && !results_path.empty()) {
      std::ofstream results_file(results_path);
      results_file << results_line << "\n";
      results_file.close();
      if (!results_file) {
        cerr << "Error: could not write '" << results_path << "'." << endl;
        cerr << "Linha nao gravada: " << results_line << endl;
        delete g_flowshop_engine;
        cleanup_binary_func();
        return 1;
      }
    }
    // one line appended to results.csv (four objectives) or results_<objective>.csv (one objective);
    // a rerun adds another line
    else if (!results_path.empty()) {
      if (!append_line_locked(results_path, results_line + "\n")) {
        cerr << "Error: could not write '" << results_path << "': " << strerror(errno) << endl;
        // the line goes to stderr (nohup.out), so the result can be recovered without rerunning
        cerr << "Linha nao gravada: " << results_line << endl;
        delete g_flowshop_engine;
        cleanup_binary_func();
        return 1;
      }
      /*cout << results_path << " <- " << results_line << endl;*/
    }
  }
  delete g_flowshop_engine;
  cleanup_binary_func();
  return 0;
}
