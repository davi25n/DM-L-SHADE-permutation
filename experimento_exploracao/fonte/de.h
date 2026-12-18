/*
  L-SHADE implemented by C++ for Special Session & Competition on Real-Parameter Single Objective Optimization at CEC-2014

  Version: 1.1  Date: 9/Jun/2014
  Written by Ryoji Tanabe (rt.ryoji.tanabe [at] gmail.com)
*/

#ifndef _HEADER_H_
#define _HEADER_H_

#include <stdlib.h>
#include <map>
#include <iostream>
#include <iomanip>
#include <string.h>
#include <vector>
#include <unordered_set>
#include <unordered_map>
#include <cstdint>
#include <math.h>
#include <chrono>
#include <limits>
#include "conversao.hpp"

using namespace std;

typedef  double variable;
typedef variable *Individual;
typedef  double Fitness;
typedef map<int, double> pattern;

extern int g_function_number;
extern int g_problem_size;
extern unsigned int g_max_num_evaluations;
// stopping criterion: true -> time limit (flowshop, --i), false -> number of evaluations (CEC, --f)
extern bool g_use_time_limit;
extern double g_max_time_ms;
extern int function_name;

extern int g_pop_size;
extern int g_memory_size;
extern double g_p_best_rate;
extern double g_arc_rate;
extern FlowShop::FlowShopEngine *g_flowshop_engine;
extern string g_objective;
// number of calls of the flowshop objective function (reset by main for each objective)
extern unsigned long long g_objective_calls;

void cec14_test_func(double *, double *,int,int,int);

class searchAlgorithm {
public:
  // virtual: `delete alg` (alg is a searchAlgorithm*) must also run the derived class destructor
  virtual ~searchAlgorithm() {}
  virtual Fitness run() = 0;
protected:
  void evaluatePopulation(const vector<Individual> &pop, vector<Fitness> &fitness);
  bool evaluateIndividualPermutational(Individual individual, Fitness &fitness);
  bool evaluateIndividualContinuous(Individual individual, Fitness &fitness);
  bool evaluateIndividual(Individual individual, Fitness &fitness);
  void initializeFitnessFunctionParameters();

  void initializeParameters();
  Individual makeNewIndividual();
  void modifySolutionWithParentMedium(Individual child, Individual parent);
  void setBestSolution(const vector<Individual> &pop, const vector<Fitness> &fitness, Individual &bsf_solution, Fitness &bsf_fitness);

  //Return random value with uniform distribution [0, 1)
  inline double randDouble() {
    return (double)rand() / (double) RAND_MAX;
  }

  /*
    Return random value from Cauchy distribution with mean "mu" and variance "gamma"
    http://www.sat.t.u-tokyo.ac.jp/~omi/random_variables_generation.html#Cauchy
  */
  inline double cauchy_g(double mu, double gamma) {
    return mu + gamma * tan(M_PI*(randDouble() - 0.5));
  }

  /*
    Return random value from normal distribution with mean "mu" and variance "gamma"
    http://www.sat.t.u-tokyo.ac.jp/~omi/random_variables_generation.html#Gauss
  */
  inline double gauss(double mu, double sigma){
    return mu + sigma * sqrt(-2.0 * log(randDouble())) * sin(2.0 * M_PI * randDouble());
  }

  //Recursive quick sort with index array
  template<class VarType>
    void sortIndexWithQuickSort(VarType array[], int first, int last, int index[]) {
    VarType x = array[(first + last) / 2];
    int i = first;
    int j = last;
    VarType temp_var = 0;
    int temp_num = 0;

    while (true) {
      while (array[i] < x) i++;    
      while (x < array[j]) j--;      
      if (i >= j) break;

      temp_var = array[i];
      array[i] = array[j];
      array[j] = temp_var;

      temp_num = index[i];
      index[i] = index[j];
      index[j] = temp_num;

      i++;
      j--;
    }

    if (first < (i -1)) sortIndexWithQuickSort(array, first, i - 1, index);
    if ((j + 1) < last) sortIndexWithQuickSort(array, j + 1, last, index);
  }

  // time limit helpers (only used when use_time_limit is true)
  inline double elapsedMs() {
    return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_time).count();
  }

  inline double avgEvalMs() {
    return timed_evals > 0 ? total_eval_ms / timed_evals : 0;
  }

  // the search stops a bit before the limit: the margin is the larger of
  // SAFETY_EVALS average evaluations and SAFETY_RATE of the time limit
  inline double safetyMarginMs() {
    const double SAFETY_EVALS = 5;
    const double SAFETY_RATE = 0.01;
    return std::max(SAFETY_EVALS * avgEvalMs(), SAFETY_RATE * max_time_ms);
  }

  // true if a task estimated to take task_ms can still finish before the time limit (minus the margin)
  inline bool hasTimeFor(double task_ms) {
    return elapsedMs() + task_ms + safetyMarginMs() <= max_time_ms;
  }

  int function_number;
  int problem_size;
  variable max_region;
  variable min_region;
  Fitness optimum;
  // acceptable error value
  Fitness epsilon;
  unsigned int max_num_evaluations;
  int pop_size;

  bool use_time_limit;
  double max_time_ms;
  std::chrono::steady_clock::time_point start_time;
  double total_eval_ms;
  long long timed_evals;
  // set when an evaluation was skipped because the time limit is near
  bool time_is_up;
};

class LSHADE: public searchAlgorithm {
public:
  virtual Fitness run();
  void setSHADEParameters();
  void reducePopulationWithSort(vector<Individual> &pop, vector<Fitness> &fitness);
  void operateCurrentToPBest1BinWithArchive(const vector<Individual> &pop, Individual child, int &target, int &p_best_individual, variable &scaling_factor, variable &cross_rate, const vector<Individual> &archive, int &arc_ind_count);

  int arc_size;
  double arc_rate;
  variable p_best_rate;
  int memory_size;
  int reduction_ind_num;
};

class DMLSHADE: public searchAlgorithm {
public:
  DMLSHADE(int max_elite_size, int number_of_patterns, int mining_generation_step);

  virtual Fitness run();
  void setSHADEParameters();
  void reducePopulationWithSort(vector<Individual> &pop, vector<Fitness> &fitness);
  void operateCurrentToPBest1BinWithArchive(const vector<Individual> &pop, Individual child, int &target, int &p_best_individual, variable &scaling_factor, variable &cross_rate, const vector<Individual> &archive, int &arc_ind_count);

  void updateElite(const vector<Individual> &pop, vector<Fitness> &fitness, int* sorted_indexes);
  vector<map<int, double>> minePatterns();
  
  int arc_size;
  double arc_rate;
  variable p_best_rate;
  int memory_size;
  int reduction_ind_num;

  int generation;
  int max_elite_size;
  int number_of_patterns;
  int mining_generation_step;

  // best individuals seen (a copy of each vector + its fitness); copies, not pointers into pop,
  // because pop rows are overwritten in place and the stored fitness would stop matching the vector
  // each entry: keys, fitness and the hash of the decoded sequence (see sequenceHash)
  vector<tuple<vector<double>, double, uint64_t>> elite;
  // hashes of the sequences in the elite: a solution only enters if its SEQUENCE is not there yet
  // (many different key vectors decode to the same sequence)
  std::unordered_set<uint64_t> elite_sequences;
  uint64_t sequenceHash(const vector<double> &keys) const;
  // is_new[i] = 1 while pop[i] has not been offered to the elite yet (aligned with pop): each
  // solution enters the elite at most once, so the elite holds the best distinct solutions seen
  vector<char> is_new;
  // unique population (USE_UNIQUE_POP): sequence and its hash for each individual of pop (aligned with pop),
  // and how many individuals of pop have each sequence. No new individual enters pop with a sequence already there
  vector<vector<int>> pop_seq;
  vector<uint64_t> pop_hash;
  std::unordered_map<uint64_t, int> pop_seq_count;
  static uint64_t hashSequence(const vector<int> &seq);
  vector<int> decodeChild(const double *child, const vector<int> &parent_seq) const;
  void popSeqRemove(int i) {
    auto it = pop_seq_count.find(pop_hash[i]);
    if (it != pop_seq_count.end() && --it->second == 0) pop_seq_count.erase(it);
  }
  void popSeqSet(int i, vector<int> seq, uint64_t h) {
    pop_seq[i] = std::move(seq);
    pop_hash[i] = h;
    pop_seq_count[h]++;
  }
  bool popHasSequence(uint64_t h) const {
    auto it = pop_seq_count.find(h);
    return it != pop_seq_count.end() && it->second > 0;
  }
  // individuals taken out of pop by reducePopulationWithSort; `elite` may still point to them,
  // so they are only freed at the end of run()
  vector<Individual> removed_individuals;
};

#endif


