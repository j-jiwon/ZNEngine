#pragma once
#include <cstddef>
#include <utility>
#include <vector>

namespace ZNSim
{
	// Solves the equations of a network, one per point: what flows in also has to flow out. A point only
	// has something to do with those it is connected to, so nearly all of the numbers in such equations
	// are 0. This leaves them out: a clinic with thousands of points takes a millisecond instead of a minute.
	class NetworkSolver
	{
	public:
		// The points and which pairs of them are connected. Takes a while, so once per network.
		void Begin(size_t points, const std::vector<std::pair<int, int>>& pairs);

		// Then for every solution: start at zero, add up the numbers, solve.
		void Clear();
		void AddAt(int point, double value) { diagonal[place[point]] += value; }
		void AddBetween(size_t pair, double value) { if (slots[pair] >= 0) values[slots[pair]] += value; }   // the same both ways
		// `sums` holds the right sides, and the answers afterwards. The equations have to be positive
		// definite, which those of networks are when every connected part has one known point.
		void Solve(std::vector<double>& sums);

	private:
		std::vector<int>    order, place;    // of the points: which is solved for first
		std::vector<int>    starts, rows;    // per point in that order: the later ones it has to do with
		std::vector<int>    slots;           // where the number of each pair is in `values`
		std::vector<int>    where;
		std::vector<double> values, diagonal, sorted;
	};
}
