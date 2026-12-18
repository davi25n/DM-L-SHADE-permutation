# DM-L-SHADE

This repository presents a hybridization of the evolutionary algorithm L-SHADE (Success-History based Adaptive Differential Evolution with Linear Population Size Reduction) with Data Mining methods.

The implementation was written over the L-SHADE code of Tanabe and Fukunaga [[1](#references)], available [HERE](https://ryojitanabe.github.io/code/LSHADE1.0.1_CEC2014.zip).

L-SHADE was hybridized with two clustering methods, K-means [[2](#references)] and X-means [[3](#references)]. Other data mining methods may be tried later. The clustering code comes from the [Pyclustering Library](https://github.com/annoviko/pyclustering).

This version applies DM-L-SHADE to the permutation flowshop problem. Each solution is a vector of real numbers, called random keys. Sorting the keys gives the order in which the jobs are processed.

> **Nota:** cada indivíduo é um vetor de números reais. Para avaliar, ordenamos esses números e a ordem obtida é a sequência dos jobs. O modo antigo, com as funções do CEC 2014, continua funcionando.

## Building

You need g++ with support for C++14. The Pyclustering library is already included in the repository.

To build the program, run `make` in the repository root. This creates the executable `solver`. The command `make debug` creates `solver_debug`, a version without optimization that is easier to inspect in a debugger. The command `make clean` removes everything that was built.

Some machines have an older compiler that does not accept C++14. In that case, build a static executable on a machine with a newer compiler and copy it over:

```bash
make clean
make LDFLAGS="./src/lib/libpyclustering.a -lm -pthread -static"
```

> **Nota:** é o caso do nosso cluster. Compilamos aqui com esse comando e levamos o executável pronto.

## Running

Run the program from the repository root. Instance files are read from the folder `src/instancias`.

To run one objective on one instance:

```bash
./solver --i Makespan Ta001_2.txt
```

The result is added as a new line to `resultados/results_Makespan.csv`. If this file does not exist yet, it is created with its header.

To run all four objectives on one instance:

```bash
./solver --i Ta001_2.txt
```

The result is added as one line to `resultados/results.csv`. This file must already exist, with its header.

When many jobs run at the same time on a cluster, add the option `--partes`:

```bash
./solver --partes --i Makespan Ta001_2.txt
```

In this case each run writes its own small file in `resultados/partes`, with a single line and no header. The files are merged at the end.

The option `--f` followed by a number from 1 to 31 runs a CEC 2014 benchmark function instead. Nothing is saved in this mode.

If the program receives an option it does not know, it stops with an error message.

### Objectives

In the definitions below, C is the time when a job finishes on the last machine and d is its due date.

The **Makespan** is the largest C among all jobs, that is, the moment the last job finishes.

The **Tardiness** is the sum of the delays of all jobs. A job that finishes before its due date counts as zero.

The **TMAX** is the largest value of C minus d among all jobs. It can be negative when every job finishes early.

The **Completion** is the sum of C over all jobs.

Tardiness and TMAX need due dates. Instances without due dates, such as VFR, only accept Makespan and Completion.

### Runs and results

Each objective is run 10 times. Each run stops after a time limit of n times m times 90 milliseconds, where n is the number of jobs and m is the number of machines.

The results line has the columns `arquivo`, `n_jobs`, `n_machines`, `media`, `melhor` and `chamadas`. They are the instance name, its size, the mean and the best result of the 10 runs, and the mean number of calls to the objective function per run. The file `results.csv` also has a column with the seed.

> **Nota:** o tempo cresce rápido com o tamanho. Uma instância VFR de 800 jobs e 60 máquinas leva 72 minutos por execução, ou 12 horas para as 10. Por isso, no cluster, rodamos um objetivo por tarefa com `--partes`.

## Instances

The instances are in the folder `src/instancias`. There are two formats.

The **Ta and I** instances have due dates. The first line has the number of jobs and the number of machines. The second line has a single number. Then comes one line per job, with pairs of machine and processing time. At the end there is a section called `Duedate` with one due date per job. The file name has the form `name_seed`, for example `Ta001_2.txt` or `I_3_10_4_1.txt`. The seed is the second piece of the name and goes to the seed column of the results.

The **VFR** instances have no due dates. The first line has the number of jobs and the number of machines, followed directly by one line per job. The file name has the form `VFR100_20_1_Gap.txt` and has no seed.

If a file is broken, for example with a bad first line, missing jobs, or fewer due dates than jobs, the program stops with an error message.

## Changes over the original DM-L-SHADE

**Flowshop with random keys.** The keys of each solution are sorted to give a job sequence, and the sequence is evaluated on the chosen objective.

**Stopping by time.** The run stops at a time limit, and the population shrinks linearly with the elapsed time.

**An elite of copies, with no repeated sequences.** The elite keeps its own copies of the solutions instead of pointers into the population. Each solution is offered to the elite only once, and two members of the elite never give the same job sequence.

**Safer pattern injection.** The patterns found by clustering never replace the best individual, and every injected pattern is evaluated.

**A population with no repeated sequences.** A new individual can only enter the population if its job sequence is not already there. A child with the same sequence as its parent is not evaluated again and keeps the parent's value. A child that repeats some other individual is discarded, and the parent stays.

**Restart when the search stalls.** If 10% of the time passes without improving the best solution, the population is restarted. This can happen until 90% of the time. On the first restart the best member of the elite is kept, on the second restart the two best, and so on, up to 10% of the population. The rest of the population is random. The elite and the memories of F and CR are kept, and the archive is emptied.

> **Nota:** a população sem repetidas e o reinício foram testados juntos no cluster, em 70 instâncias Ta e VFR, com Makespan e Completion. Essa combinação teve o melhor desempenho nos dois objetivos e ainda gastou de 5% a 9% menos chamadas da função objetivo.

## References

[1] Tanabe, Ryoji and Alex S. Fukunaga. “Improving the search performance of SHADE using linear population size reduction.” *2014 IEEE Congress on Evolutionary Computation (CEC)* (2014): 1658-1665. (Available [HERE](https://ryojitanabe.github.io/pdf/tf-cec2014.pdf)).

[2] R. Duda and P. Hart. Pattern Classification and Scene Analysis. John
Wiley & Sons, 1973.

[3] D. Pelleg and A. W. Moore. “X-means: Extending K-means with Efficient Estimation of the Number of Clusters”. In *Proceedings of the Seventeenth International Conference on Machine Learning (ICML '00)*. Morgan Kaufmann Publishers Inc., San Francisco, CA, USA, 2000, pp. 727–734 (Available [HERE](https://www.cs.cmu.edu/~dpelleg/download/xmeans.pdf)).
