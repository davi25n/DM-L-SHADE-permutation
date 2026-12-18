/*
  DM-L-SHADE implemented by C++

  Version: 1.0   Date: 30/Dez/2024
  Written by Raphael Gomes Santos (raphaelgoms [at] gmail.com)
*/

#include"de.h"

// variants compiled from this file: USE_RESTART (idea B, restart on stagnation) and USE_UNIQUE_POP (no two
// individuals of the population with the same sequence; a child with its parent's sequence is not evaluated)
#ifndef USE_RESTART
#define USE_RESTART 0
#endif
#ifndef USE_UNIQUE_POP
#define USE_UNIQUE_POP 0
#endif

// restart on stagnation (idea B): when RESTART_WINDOW of the budget (time or evaluations) passes without a
// novelty (an improvement of the best or a restart), the population is restarted, until RESTART_LAST of the budget
#ifndef RESTART_WINDOW
#define RESTART_WINDOW 0.10
#endif
#ifndef RESTART_LAST
#define RESTART_LAST 0.90
#endif
// at the r-th restart the r best of the elite are kept, at most RESTART_KEEP_RATE of the population (at least 1)
#ifndef RESTART_KEEP_RATE
#define RESTART_KEEP_RATE 0.10
#endif
#include <algorithm>
#include <pyclustering/cluster/kmeans.hpp>
#include <pyclustering/cluster/xmeans.hpp>
#include <pyclustering/cluster/random_center_initializer.hpp>

using namespace pyclustering;
using namespace pyclustering::clst;

DMLSHADE::DMLSHADE(int max_elite_size, int number_of_patterns, int mining_generation_step)
{
  this->max_elite_size = max_elite_size;
  this->number_of_patterns = number_of_patterns;
  this->mining_generation_step = mining_generation_step;
  generation = 0;
}

Fitness DMLSHADE::run()
{
    cout << scientific << setprecision(8);
    initializeParameters();
    setSHADEParameters();

    vector<Individual> pop;
    vector<Fitness> fitness(pop_size, 0);
    vector<Individual> children;
    vector<Fitness> children_fitness(pop_size, 0);

    // initialize population
    for (int i = 0; i < pop_size; i++)
    {
        pop.push_back(makeNewIndividual());
        children.push_back((variable *)malloc(sizeof(variable) * problem_size));
    }

    // evaluate the initial population's fitness values
    evaluatePopulation(pop, fitness);
    // the whole initial population is new: it is offered to the elite in the first updateElite
    is_new.assign(pop_size, 1);

    // unique population: only in flowshop mode (CEC has no sequences)
    const bool unique_pop = USE_UNIQUE_POP && g_flowshop_engine != nullptr;
    vector<char> same_as_parent(pop_size, 0);  // child i has the same sequence as pop[i] (not evaluated)
    if (unique_pop) {
        pop_seq.assign(pop_size, vector<int>());
        pop_hash.assign(pop_size, 0);
        pop_seq_count.clear();
        // the random initial population may repeat a sequence only in tiny instances (n! < population)
        for (int i = 0; i < pop_size; i++) {
            vector<int> seq = g_flowshop_engine->bucket_sort_decode(vector<double>(pop[i], pop[i] + problem_size), 0, problem_size);
            uint64_t h = hashSequence(seq);
            popSeqSet(i, std::move(seq), h);
        }
    }
    // a child enters pop only if its sequence is not there yet (its parent's own sequence does not count:
    // the child replaces it). Updates the sequence of position i when it enters
    auto admit_child = [&](int i, Individual child) -> bool {
        if (same_as_parent[i]) return true;
        vector<int> seq = decodeChild(child, pop_seq[i]);
        uint64_t h = hashSequence(seq);
        if (h == pop_hash[i]) return true;    // same sequence as the parent (keys with ties)
        if (popHasSequence(h)) return false;  // repeats another individual: the parent stays
        popSeqRemove(i);
        popSeqSet(i, std::move(seq), h);
        return true;
    };

    Individual bsf_solution = (variable *)malloc(sizeof(variable) * problem_size);
    Fitness bsf_fitness;
    int nfes = 0;

    if ((fitness[0] - optimum) < epsilon)
        fitness[0] = optimum;
    bsf_fitness = fitness[0];
    for (int j = 0; j < problem_size; j++)
        bsf_solution[j] = pop[0][j];
    /////////////////////////////////////////////////////////////////////////
    for (int i = 0; i < pop_size; i++)
    {
        nfes++;

        if ((fitness[i] - optimum) < epsilon)
            fitness[i] = optimum;

        if (fitness[i] < bsf_fitness)
        {
            bsf_fitness = fitness[i];
            for (int j = 0; j < problem_size; j++)
                bsf_solution[j] = pop[i][j];
        }

        // if (nfes % 1000 == 0) {
        //   //      cout << nfes << " " << bsf_fitness - optimum << endl;
        //   cout << bsf_fitness - optimum << endl;
        // }

        if (!use_time_limit && nfes >= max_num_evaluations)
            break;
    }
    ////////////////////////////////////////////////////////////////////////////

    // for external archive
    int arc_ind_count = 0;
    int random_selected_arc_ind;
    vector<Individual> archive;
    for (int i = 0; i < arc_size; i++)
        archive.push_back((variable *)malloc(sizeof(variable) * problem_size));

    int num_success_params;
    vector<variable> success_sf;
    vector<variable> success_cr;
    vector<variable> dif_fitness;

    // the contents of M_f and M_cr are all initialiezed 0.5
    vector<variable> memory_sf(memory_size, 0.5);
    vector<variable> memory_cr(memory_size, 0.5);

    variable temp_sum_sf;
    variable temp_sum_cr;
    variable sum;
    variable weight;

    // memory index counter
    int memory_pos = 0;

    // for new parameters sampling
    variable mu_sf, mu_cr;
    int random_selected_period;
    variable *pop_sf = (variable *)malloc(sizeof(variable) * pop_size);
    variable *pop_cr = (variable *)malloc(sizeof(variable) * pop_size);

    // for current-to-pbest/1
    int p_best_ind;
    int p_num = round(pop_size * p_best_rate);
    int *sorted_array = (int *)malloc(sizeof(int) * pop_size);
    Fitness *temp_fit = (Fitness *)malloc(sizeof(Fitness) * pop_size);

    // for linear population size reduction
    int max_pop_size = pop_size;
    int min_pop_size = 4;
    int plan_pop_size;

    // Patterns set 
    // I'm using a map because the pattern does not necessarily have the same number 
    // of variables that a solution
    vector<map<int, double>> patterns;

    // duration of the last pattern mining, used to check if there is time for the next one
    double last_mining_ms = 0;

    // restart on stagnation: progress (0..1) of the last novelty, best already seen and number of restarts
    double last_novelty = 0;
    Fitness last_bsf_seen = bsf_fitness;
    int n_restarts = 0;

    // main loop
    // stopping criterion: time limit (flowshop) or number of fitness evaluations (CEC)
    while (use_time_limit ? (!time_is_up && hasTimeFor(avgEvalMs())) : (nfes < max_num_evaluations))
    {
        generation++;
        for (int i = 0; i < pop_size; i++)
            sorted_array[i] = i;
        for (int i = 0; i < pop_size; i++)
            temp_fit[i] = fitness[i];
        sortIndexWithQuickSort(&temp_fit[0], 0, pop_size - 1, sorted_array);

        // Mining steps
        updateElite(pop, fitness, sorted_array);
        if (generation % mining_generation_step == 0){
            if (use_time_limit && !hasTimeFor(last_mining_ms))
                break;
            double mining_start_ms = elapsedMs();
            patterns = minePatterns();
            last_mining_ms = elapsedMs() - mining_start_ms;

            // max patterns insertions: at most pop_size - 1, so the best individual (sorted_array[0]) is never
            // overwritten; at the end of the run the population (down to 4) is smaller than the number of patterns
            int mpi = min((int)patterns.size(), pop_size - 1);
            if (g_flowshop_engine != nullptr) {
                // `placed` counts the patterns injected (they replace the worst individuals, at most mpi);
                // with a unique population a pattern whose sequence is already in pop is skipped (not evaluated)
                int placed = 0;
                for (size_t i = 0; i < patterns.size() && placed < mpi; i++) {
                    vector<int> pat_seq;
                    uint64_t pat_hash = 0;
                    if (unique_pop) {
                        vector<double> pat_keys(problem_size);
                        for (int j = 0; j < problem_size; j++)
                            pat_keys[j] = patterns[i].at(j);
                        pat_seq = g_flowshop_engine->bucket_sort_decode(pat_keys, 0, problem_size);
                        pat_hash = hashSequence(pat_seq);
                        if (popHasSequence(pat_hash)) continue;
                    }
                    int idx = sorted_array[pop_size - 1 - placed];
                    placed++;
                    for (size_t j = 0; j < problem_size; j++) {
                        pop[idx][j] = patterns[i][j];
                    }
                    if (unique_pop) {
                        popSeqRemove(idx);
                        popSeqSet(idx, std::move(pat_seq), pat_hash);
                    }
                    // the pattern is a new point (a cluster center, never evaluated): evaluate it so
                    // fitness[idx] matches pop[idx]; if the time limit is reached, stop the insertions
                    if (!evaluateIndividualPermutational(pop[idx], fitness[idx]))
                        break;  // time is up: the run ends after this generation
                    nfes++;
                    is_new[idx] = 1;  // the injected pattern is a new solution
                    if (fitness[idx] < bsf_fitness) {
                        bsf_fitness = fitness[idx];
                        for (int j = 0; j < problem_size; j++)
                            bsf_solution[j] = pop[idx][j];
                    }
                }
            }
            else {
                for (size_t i = 0; i < mpi; i++) {
                    int idx = sorted_array[pop_size - 1 - i];
                    for (size_t j = 0; j < problem_size; j++) {
                        pop[idx][j] = patterns[i][j];
                    }
                    // the pattern is a new point (a cluster center, never evaluated): evaluate it so
                    // fitness[idx] matches pop[idx] (CEC mode has no time limit)
                    cec14_test_func(pop[idx], &fitness[idx], problem_size, 1, function_number);
                    nfes++;
                    is_new[idx] = 1;  // the injected pattern is a new solution
                    if (fitness[idx] < bsf_fitness) {
                        bsf_fitness = fitness[idx];
                        for (int j = 0; j < problem_size; j++)
                            bsf_solution[j] = pop[idx][j];
                    }
                }
            }
        }

        for (int target = 0; target < pop_size; target++)
        {
            // In each generation, CR_i and F_i used by each individual x_i are generated by first selecting 
            // an index r_i randomly from [1, H]
            random_selected_period = rand() % memory_size;
            mu_sf = memory_sf[random_selected_period];
            mu_cr = memory_cr[random_selected_period];

            // generate CR_i and repair its value
            if (mu_cr == -1)
            {
                pop_cr[target] = 0;
            }
            else
            {
                pop_cr[target] = gauss(mu_cr, 0.1);
                if (pop_cr[target] > 1)
                    pop_cr[target] = 1;
                else if (pop_cr[target] < 0)
                    pop_cr[target] = 0;
            }

            // generate F_i and repair its value
            do
            {
                pop_sf[target] = cauchy_g(mu_sf, 0.1);
            } while (pop_sf[target] <= 0);

            if (pop_sf[target] > 1)
                pop_sf[target] = 1;

            // p-best individual is randomly selected from the top pop_size *  p_i members
            p_best_ind = sorted_array[rand() % p_num];
            operateCurrentToPBest1BinWithArchive(pop, &children[target][0], target, p_best_ind, pop_sf[target], pop_cr[target], archive, arc_ind_count);
        }

        // evaluate the children's fitness values
        if (unique_pop) {
            // a child with the same sequence as its parent has the parent's fitness: no evaluation (n comparisons
            // instead of an evaluation). Ties in the keys count as "different" and are evaluated normally
            for (int i = 0; i < pop_size; i++) {
                same_as_parent[i] = 1;
                const vector<int> &seq = pop_seq[i];
                for (int t = 1; t < problem_size; t++)
                    if (!(children[i][seq[t - 1]] < children[i][seq[t]])) { same_as_parent[i] = 0; break; }
                if (same_as_parent[i]) {
                    children_fitness[i] = fitness[i];
                    continue;
                }
                if (!evaluateIndividual(children[i], children_fitness[i])) {
                    // time is up: the children not evaluated get infinite fitness (never selected)
                    for (int k = i; k < pop_size; k++) {
                        children_fitness[k] = std::numeric_limits<Fitness>::infinity();
                        same_as_parent[k] = 0;
                    }
                    break;
                }
            }
        }
        else
            evaluatePopulation(children, children_fitness);

        /////////////////////////////////////////////////////////////////////////
        // update the bsf-solution and check the current number of fitness evaluations
        //  if the current number of fitness evaluations over the max number of fitness evaluations, the search is terminated
        //  So, this program is unconcerned about L-SHADE algorithm directly
        for (int i = 0; i < pop_size; i++)
        {
            nfes++;

            // following the rules of CEC 2014 real parameter competition,
            // if the gap between the error values of the best solution found and the optimal solution was 10^{−8} or smaller,
            // the error was treated as 0
            if ((children_fitness[i] - optimum) < epsilon)
                children_fitness[i] = optimum;

            if (children_fitness[i] < bsf_fitness)
            {
                bsf_fitness = children_fitness[i];
                for (int j = 0; j < problem_size; j++)
                    bsf_solution[j] = children[i][j];
            }

            // if (nfes % 1000 == 0) {
            // //      cout << nfes << " " << bsf_fitness - optimum << endl;
            // 	cout << bsf_fitness - optimum << endl;
            // }
            if (!use_time_limit && nfes >= max_num_evaluations)
                break;
        }
        ////////////////////////////////////////////////////////////////////////////

        // generation alternation
        for (int i = 0; i < pop_size; i++)
        {
            if (children_fitness[i] == fitness[i])
            {
                if (unique_pop && !admit_child(i, children[i]))
                    continue;  // its sequence is already in the population: the parent stays
                fitness[i] = children_fitness[i];
                for (int j = 0; j < problem_size; j++)
                    pop[i][j] = children[i][j];
                // the child replaced its parent: a new solution in this position (with the parent's sequence it
                // is the same solution, already offered to the elite)
                if (!(unique_pop && same_as_parent[i]))
                    is_new[i] = 1;
            }
            else if (children_fitness[i] < fitness[i])
            {
                if (unique_pop && !admit_child(i, children[i]))
                    continue;  // its sequence is already in the population: the parent stays
                // parent vectors x_i which were worse than the trial vectors u_i are preserved
                if (arc_size > 1)
                {
                    if (arc_ind_count < arc_size)
                    {
                        for (int j = 0; j < problem_size; j++)
                            archive[arc_ind_count][j] = pop[i][j];
                        arc_ind_count++;
                    }
                    // Whenever the size of the archive exceeds, randomly selected elements are deleted to make space for the newly inserted elements
                    else
                    {
                        random_selected_arc_ind = rand() % arc_size;
                        for (int j = 0; j < problem_size; j++)
                            archive[random_selected_arc_ind][j] = pop[i][j];
                    }
                }

                dif_fitness.push_back(fabs(fitness[i] - children_fitness[i]));
                fitness[i] = children_fitness[i];
                for (int j = 0; j < problem_size; j++)
                    pop[i][j] = children[i][j];
                is_new[i] = 1;  // the child replaced its parent: a new solution in this position

                // successful parameters are preserved in S_F and S_CR
                success_sf.push_back(pop_sf[i]);
                success_cr.push_back(pop_cr[i]);
            }
        }

        num_success_params = success_sf.size();

        // if numeber of successful parameters > 0, historical memories are updated
        if (num_success_params > 0)
        {
            memory_sf[memory_pos] = 0;
            memory_cr[memory_pos] = 0;
            temp_sum_sf = 0;
            temp_sum_cr = 0;
            sum = 0;

            for (int i = 0; i < num_success_params; i++)
                sum += dif_fitness[i];

            // weighted lehmer mean
            for (int i = 0; i < num_success_params; i++)
            {
                weight = dif_fitness[i] / sum;

                memory_sf[memory_pos] += weight * success_sf[i] * success_sf[i];
                temp_sum_sf += weight * success_sf[i];

                memory_cr[memory_pos] += weight * success_cr[i] * success_cr[i];
                temp_sum_cr += weight * success_cr[i];
            }

            memory_sf[memory_pos] /= temp_sum_sf;

            if (temp_sum_cr == 0 || memory_cr[memory_pos] == -1)
                memory_cr[memory_pos] = -1;
            else
                memory_cr[memory_pos] /= temp_sum_cr;

            // increment the counter
            memory_pos++;
            if (memory_pos >= memory_size)
                memory_pos = 0;

            // clear out the S_F, S_CR and delta fitness
            success_sf.clear();
            success_cr.clear();
            dif_fitness.clear();
        }

        // calculate the population size in the next generation
        if (use_time_limit)
            plan_pop_size = round(((min_pop_size - max_pop_size) * min(elapsedMs() / max_time_ms, 1.0)) + max_pop_size);
        else
            plan_pop_size = round((((min_pop_size - max_pop_size) / (double)max_num_evaluations) * nfes) + max_pop_size);

        if (pop_size > plan_pop_size)
        {
            reduction_ind_num = pop_size - plan_pop_size;
            if (pop_size - reduction_ind_num < min_pop_size)
                reduction_ind_num = pop_size - min_pop_size;

            reducePopulationWithSort(pop, fitness);

            // resize the archive size
            arc_size = pop_size * g_arc_rate;
            if (arc_ind_count > arc_size)
                arc_ind_count = arc_size;

            // resize the number of p-best individuals
            p_num = round(pop_size * p_best_rate);
            if (p_num <= 1)
                p_num = 2;
        }

#if USE_RESTART
        // restart on stagnation (idea B)
        // progress of the run in the stopping criterion in use: fraction of the time or of the evaluations
        double progress = use_time_limit ? min(elapsedMs() / max_time_ms, 1.0) : (double)nfes / max_num_evaluations;
        if (bsf_fitness < last_bsf_seen) {  // novelty: the best improved in this generation
            last_bsf_seen = bsf_fitness;
            last_novelty = progress;
        }
        if (progress - last_novelty >= RESTART_WINDOW && progress < RESTART_LAST && !elite.empty()) {
            n_restarts++;
            // offer to the elite what the last generation produced (updateElite only runs at the start of the
            // next generation): nothing of the old region is discarded before passing through the elite
            for (int i = 0; i < pop_size; i++)
                sorted_array[i] = i;
            updateElite(pop, fitness, sorted_array);
            // the r-th restart keeps the r best of the elite (sorted by fitness, distinct sequences), with their
            // stored fitness (no evaluation); at most RESTART_KEEP_RATE of the population, at least 1
            int keep = min(n_restarts, max(1, (int)(RESTART_KEEP_RATE * pop_size)));
            keep = min(keep, (int)elite.size());
            for (int i = 0; i < keep; i++) {
                const vector<double> &keys = get<0>(elite[i]);
                for (int j = 0; j < problem_size; j++)
                    pop[i][j] = keys[j];
                fitness[i] = get<1>(elite[i]);
                is_new[i] = 0;  // already in the elite
            }
            // the rest of the population: uniform random, like the initial population, evaluated now
            for (int i = keep; i < pop_size; i++) {
                for (int j = 0; j < problem_size; j++)
                    pop[i][j] = ((max_region - min_region) * randDouble()) + min_region;
                is_new[i] = 1;
            }
            for (int i = keep; i < pop_size; i++) {
                if (!evaluateIndividual(pop[i], fitness[i])) {
                    // time is up: the ones not evaluated get infinite fitness (never selected) and the run ends
                    for (int k = i; k < pop_size; k++)
                        fitness[k] = std::numeric_limits<Fitness>::infinity();
                    break;
                }
                nfes++;
                if ((fitness[i] - optimum) < epsilon)
                    fitness[i] = optimum;
                if (fitness[i] < bsf_fitness) {
                    bsf_fitness = fitness[i];
                    for (int j = 0; j < problem_size; j++)
                        bsf_solution[j] = pop[i][j];
                }
            }
            // the archive holds parents of the old region: emptied so it does not pull the search back there.
            // The elite and the memories of F and CR (memory_sf, memory_cr, memory_pos) are kept
            arc_ind_count = 0;
            last_bsf_seen = bsf_fitness;
            last_novelty = progress;  // the restart is a novelty: the next window starts now
            if (unique_pop) {
                // the population was replaced: recompute the sequence of every individual
                pop_seq_count.clear();
                for (int i = 0; i < pop_size; i++) {
                    vector<int> seq = g_flowshop_engine->bucket_sort_decode(vector<double>(pop[i], pop[i] + problem_size), 0, problem_size);
                    uint64_t h = hashSequence(seq);
                    popSeqSet(i, std::move(seq), h);
                }
            }
        }
#endif
    }

    Fitness result = bsf_fitness - optimum;

    // free all the memory allocated by this run; without this, every run of the same process kept its
    // population, children and archive allocated. `elite` is cleared so the next run starts empty
    elite.clear();
    elite_sequences.clear();
    is_new.clear();
    pop_seq.clear();
    pop_hash.clear();
    pop_seq_count.clear();
    for (Individual individual : pop) free(individual);
    for (Individual individual : removed_individuals) free(individual);
    for (Individual individual : children) free(individual);
    for (Individual individual : archive) free(individual);
    removed_individuals.clear();
    free(bsf_solution);
    free(pop_sf);
    free(pop_cr);
    free(sorted_array);
    free(temp_fit);

    return result;
}

void DMLSHADE::operateCurrentToPBest1BinWithArchive(const vector<Individual> &pop, Individual child, int &target, int &p_best_individual, variable &scaling_factor, variable &cross_rate, const vector<Individual> &archive, int &arc_ind_count) {
  int r1, r2;
  
  do {
    r1 = rand() % pop_size;
  } while (r1 == target);
  do {
    r2 = rand() % (pop_size + arc_ind_count);
  } while ((r2 == target) || (r2 == r1));

  int random_variable = rand() % problem_size;
  
  if (r2 >= pop_size) {
    r2 -= pop_size;
    for (int i = 0; i < problem_size; i++) {
      if ((randDouble() < cross_rate) || (i == random_variable)) {
	child[i] = pop[target][i] + scaling_factor * (pop[p_best_individual][i] - pop[target][i]) + scaling_factor * (pop[r1][i] - archive[r2][i]);
      }
      else {
	child[i] = pop[target][i];
      }
    }
  }
  else {
    for (int i = 0; i < problem_size; i++) {
      if ((randDouble() < cross_rate) || (i == random_variable)) {
	child[i] = pop[target][i] + scaling_factor * (pop[p_best_individual][i] - pop[target][i]) + scaling_factor * (pop[r1][i] - pop[r2][i]);
      }
      else {
	child[i] = pop[target][i];
      }
    }
  }

  //If the mutant vector violates bounds, the bound handling method is applied
  modifySolutionWithParentMedium(child,  pop[target]);
}

void DMLSHADE::updateElite(const vector<Individual> &pop, vector<Fitness> &fitness, int* sorted_indexes)
{
    bool elite_full = elite.size() >= (size_t)max_elite_size;
    double worst_in_elite = elite_full ? get<1>(elite.back()) : 0.0;  // elite is sorted: back() is the worst
    for (size_t i = 0; i < pop.size(); i++) {
        // only solutions not offered yet: an unchanged individual would add a duplicate of itself
        if (!is_new[sorted_indexes[i]]) continue;
        is_new[sorted_indexes[i]] = 0;
        // a full elite only accepts solutions at least as good as its worst one: skip the others before decoding
        if (elite_full && fitness[sorted_indexes[i]] > worst_in_elite) continue;
        Individual ind = pop[sorted_indexes[i]];
        // with a unique population the hash of the sequence is already known (no decoding)
        uint64_t seq_hash = pop_hash.empty() ? sequenceHash(vector<double>(ind, ind + problem_size))
                                             : pop_hash[sorted_indexes[i]];
        // same sequence already in the elite (with other keys): it would be a disguised duplicate
        if (!elite_sequences.insert(seq_hash).second) continue;
        elite.push_back({ vector<double>(ind, ind + problem_size), fitness[sorted_indexes[i]], seq_hash });
    }
    std::sort(elite.begin(), elite.end(), [](const tuple<vector<double>, double, uint64_t> &el1, const tuple<vector<double>, double, uint64_t> &el2) {
      return get<1>(el1) < get<1>(el2);
    });

    if (elite.size() > max_elite_size) {
        for (size_t k = max_elite_size; k < elite.size(); k++)
            elite_sequences.erase(get<2>(elite[k]));
        elite.erase(elite.begin() + max_elite_size, elite.end());
    }
}


vector<map<int, double>> DMLSHADE::minePatterns()
{
    vector<vector<double>> data;
    for (size_t i = 0; i < elite.size(); i++)
        data.push_back(get<0>(elite[i]));

    vector<vector<double> > start_centers;
    xmeans_data output_result;
    long seed = 1;

    if (number_of_patterns> 0)
	{
		output_result.clusters().clear();
		random_center_initializer(number_of_patterns, seed).initialize(data, start_centers);
		pyclustering::clst::kmeans solver(start_centers);
		solver.process(data, output_result);
	} 
	else 
	{
		random_center_initializer(1, seed).initialize(data, start_centers);
		xmeans solver(start_centers, elite.size(), 1e-4, splitting_type::BAYESIAN_INFORMATION_CRITERION, 1, seed);
		solver.process(data, output_result);
	}
	
     //possivel padronização baseado na ordem de chegada e não de fitness
    vector<map<int, double>> patterns; //mineração de dados = injeção de copias de um ponto
    auto centers = output_result.centers();
	for(auto center:centers) {
        map<int, double> _pattern;
		for (size_t j = 0; j < problem_size; j++) {	
			_pattern.insert(pair<int, double>(j, center[j]));
		}
		patterns.push_back(_pattern);
	}
    return patterns;
}

void DMLSHADE::reducePopulationWithSort(vector<Individual> &pop, vector<Fitness> &fitness) {
  int worst_ind;

  for (int i = 0; i < reduction_ind_num; i++) {
    worst_ind = 0;
    for (int j = 1; j < pop_size; j++) {
      if (fitness[j] > fitness[worst_ind]) worst_ind = j;
    }

    // kept (not freed) because `elite` may still point to it; freed at the end of run()
    removed_individuals.push_back(pop[worst_ind]);
    pop.erase(pop.begin() + worst_ind);
    is_new.erase(is_new.begin() + worst_ind);  // keeps is_new aligned with pop
    if (!pop_hash.empty()) {  // unique population: the sequence leaves with the individual
      popSeqRemove(worst_ind);
      pop_seq.erase(pop_seq.begin() + worst_ind);
      pop_hash.erase(pop_hash.begin() + worst_ind);
    }
    fitness.erase(fitness.begin() + worst_ind);
    pop_size--;
  }
}

void  DMLSHADE::setSHADEParameters() {
  arc_rate = g_arc_rate;
  arc_size = (int)round(pop_size * arc_rate);
  p_best_rate = g_p_best_rate;
  memory_size = g_memory_size;
}

// hash of the sequence that the keys decode to (the same decoding used by the objective function),
// so key vectors that give the same sequence get the same hash. CEC mode (no sequence): hash of the keys
uint64_t DMLSHADE::sequenceHash(const vector<double> &keys) const
{
    uint64_t h = 1469598103934665603ULL;  // FNV-1a, 64 bits
    if (g_flowshop_engine != nullptr) {
        return hashSequence(g_flowshop_engine->bucket_sort_decode(keys, 0, problem_size));
    } else {
        for (double x : keys) {
            uint64_t bits;
            memcpy(&bits, &x, sizeof bits);
            h ^= bits;
            h *= 1099511628211ULL;
        }
    }
    return h;
}

// FNV-1a (64 bits) of a sequence of jobs: the hash used by the elite and by the unique population
uint64_t DMLSHADE::hashSequence(const vector<int> &seq)
{
    uint64_t h = 1469598103934665603ULL;
    for (int job : seq) {
        h ^= (uint64_t)job;
        h *= 1099511628211ULL;
    }
    return h;
}

// sequence of a child, starting from its parent's sequence: insertion sort, cheap when the child changed the
// order of few jobs. Falls back to bucket_sort_decode when the order changed a lot or there are ties in the keys,
// so the result is always the sequence that the objective function evaluates
vector<int> DMLSHADE::decodeChild(const double *child, const vector<int> &parent_seq) const
{
    vector<int> out(parent_seq);
    long moves = 0, budget = 8L * problem_size;
    bool ok = true;
    for (int i = 1; i < problem_size && ok; i++) {
        int x = out[i];
        double kx = child[x];
        int j = i - 1;
        while (j >= 0 && child[out[j]] > kx) {
            out[j + 1] = out[j];
            j--;
            if (++moves > budget) { ok = false; break; }
        }
        if (ok) out[j + 1] = x;
    }
    if (ok)
        for (int i = 1; i < problem_size; i++)
            if (child[out[i - 1]] == child[out[i]]) { ok = false; break; }  // tie: the order is not unique
    if (ok) return out;
    return g_flowshop_engine->bucket_sort_decode(vector<double>(child, child + problem_size), 0, problem_size);
}
