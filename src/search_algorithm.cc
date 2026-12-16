/*
  L-SHADE implemented by C++ for Special Session & Competition on Real-Parameter Single Objective Optimization at CEC-2014
  
  Version: 1.1   Date: 9/Jun/2014
  Written by Ryoji Tanabe (rt.ryoji.tanabe [at] gmail.com)
*/

#include"de.h"

void searchAlgorithm::initializeParameters() {
  function_number = g_function_number;
  problem_size = g_problem_size;
  max_num_evaluations = g_max_num_evaluations;
  pop_size = g_pop_size;
  use_time_limit = g_use_time_limit;
  max_time_ms = g_max_time_ms;
  start_time = std::chrono::steady_clock::now();
  total_eval_ms = 0;
  timed_evals = 0;
  time_is_up = false;
  initializeFitnessFunctionParameters();
}

// evaluates the first pop_size individuals of pop, writing each value in the same position of fitness.
// Used by LSHADE::run and DMLSHADE::run (initial population and children of each generation)
void searchAlgorithm::evaluatePopulation(const vector<Individual> &pop, vector<Fitness> &fitness) {
  if (g_flowshop_engine != nullptr) {
    for (int i = 0; i < pop_size; i++) {
      // not enough time for one more evaluation: the remaining individuals get an infinite
      // fitness, so they never replace their parents, and the search is terminated
      if (!evaluateIndividualPermutational(pop[i], fitness[i])) {
        for (int k = i; k < pop_size; k++)
          fitness[k] = std::numeric_limits<Fitness>::infinity();
        break;
      }
    }
  }else {
      for (int i = 0; i < pop_size; i++) {
        cec14_test_func(pop[i],  &fitness[i], problem_size, 1, function_number);
      }
  }
  
}

// flowshop: decodes the random keys of one individual into a job sequence and evaluates the current
// objective (g_objective). Counts the call (g_objective_calls) and updates the average evaluation time.
// Returns false, without evaluating, when the time limit does not allow one more evaluation
// (and marks the search as terminated)
bool searchAlgorithm::evaluateIndividualPermutational(Individual individual, Fitness &fitness) {
  if (use_time_limit && !hasTimeFor(avgEvalMs())) {
    time_is_up = true;
    return false;
  }
  auto eval_start = std::chrono::steady_clock::now();
  vector<double> keys(individual, individual + problem_size);
  fitness = g_flowshop_engine->evaluate(keys, "PFS", g_objective);
  g_objective_calls++;
  total_eval_ms += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - eval_start).count();
  timed_evals++;
  return true;
}

// CEC 2014 benchmark function (--f mode): no time limit, so it always evaluates and returns true
bool searchAlgorithm::evaluateIndividualContinuous(Individual individual, Fitness &fitness) {
  cec14_test_func(individual, &fitness, problem_size, 1, function_number);
  return true;
}

// evaluates one individual with the evaluation of the current problem: flowshop (--i) or CEC (--f).
// Returns false only when the flowshop time limit is reached (see evaluateIndividualPermutational)
bool searchAlgorithm::evaluateIndividual(Individual individual, Fitness &fitness) {//funçoes evaluate sendo usadas tanto em 2 lugares de dm-lshade.cc quanto em searchAlgorithm::evaluatePopulation
  if (g_flowshop_engine != nullptr)                                                // data-mining e evaluate
    return evaluateIndividualPermutational(individual, fitness);// evaluateIndividualContinuous pouco usado devido à simplicidade, mas existente
  else                                                          // para facilitar alguns usos posteriores
    return evaluateIndividualContinuous(individual, fitness);
}

void searchAlgorithm::initializeFitnessFunctionParameters() {
  //epsilon is an acceptable error value.
  epsilon = pow(10.0, -8);
  max_region = g_flowshop_engine != nullptr ? 1: 100.0;
  min_region = g_flowshop_engine != nullptr ? 0: -100.0;

  optimum = g_flowshop_engine != nullptr ? 0 : function_number * 100;//incluir calcular lower bound
}

//set best solution (bsf_solution) and its fitness value (bsf_fitness) in the initial population
void searchAlgorithm::setBestSolution(const vector<Individual> &pop, const vector<Fitness> &fitness, Individual &bsf_solution, Fitness &bsf_fitness) {
  int current_best_individual = 0;

  for (int i = 1; i < pop_size; i++) {
    if (fitness[current_best_individual] > fitness[i]) {
      current_best_individual = i;
    }
  }

  bsf_fitness = fitness[current_best_individual];
  for (int i = 0; i < problem_size; i++) {
    bsf_solution[i] = pop[current_best_individual][i];
  }
}

// make new individual randomly
Individual searchAlgorithm::makeNewIndividual() {
  Individual individual = (variable*)malloc(sizeof(variable) * problem_size);

  for (int i = 0; i < problem_size; i++) {
    individual[i] = ((max_region - min_region) * randDouble()) + min_region;//sorteio de um valor aleatorio entre min_region e max_region
  }

  return individual;
}

/*
  For each dimension j, if the mutant vector element v_j is outside the boundaries [x_min , x_max], we applied this bound handling method
  If you'd like to know that precisely, please read:
  J. Zhang and A. C. Sanderson, "JADE: Adaptive differential evolution with optional external archive,"
  IEEE Tran. Evol. Comput., vol. 13, no. 5, pp. 945–958, 2009.
 */
void searchAlgorithm::modifySolutionWithParentMedium(Individual child, Individual parent) {
  int l_problem_size = problem_size;
  variable l_min_region = min_region;
  variable l_max_region = max_region;

  for (int j = 0; j < l_problem_size; j++) {
    if (child[j] < l_min_region) {
      child[j]= (l_min_region + parent[j]) / 2.0;
    }
    else if (child[j] > l_max_region) {
      child[j]= (l_max_region + parent[j]) / 2.0;
    }
  }
}

