#include "NetworkSolver.h"
#include <algorithm>
#include <set>

using namespace ZNSim;

void NetworkSolver::Begin(size_t points, const std::vector<std::pair<int, int>>& pairs)
{
	const int count = static_cast<int>(points);
	std::vector<std::set<int>> beside(points);
	for (const auto& [a, b] : pairs)
		if (a != b)
		{
			beside[a].insert(b);
			beside[b].insert(a);
		}

	// Solving for a point connects all of its neighbours to each other. Those with the fewest go first,
	// so that few new connections come up.
	std::set<std::pair<size_t, int>> waiting;
	for (int i = 0; i < count; ++i)
		waiting.emplace(beside[i].size(), i);
	order.clear();
	place.assign(points, 0);
	std::vector<std::vector<int>> later(points);
	while (!waiting.empty())
	{
		const int point = waiting.begin()->second;
		waiting.erase(waiting.begin());
		place[point] = static_cast<int>(order.size());
		order.push_back(point);
		later[point].assign(beside[point].begin(), beside[point].end());
		for (const int a : later[point])
		{
			waiting.erase({ beside[a].size(), a });
			beside[a].erase(point);
			for (const int b : later[point])
				if (a != b)
					beside[a].insert(b);
			waiting.emplace(beside[a].size(), a);
		}
		beside[point].clear();
	}

	starts.assign(1, 0);
	rows.clear();
	for (const int point : order)
	{
		for (const int other : later[point])
			rows.push_back(place[other]);
		std::sort(rows.begin() + starts.back(), rows.end());
		starts.push_back(static_cast<int>(rows.size()));
	}
	slots.clear();
	for (const auto& [a, b] : pairs)
	{
		const int first = (std::min)(place[a], place[b]), second = (std::max)(place[a], place[b]);
		slots.push_back(first == second ? -1
			: static_cast<int>(std::lower_bound(rows.begin() + starts[first], rows.begin() + starts[first + 1], second) - rows.begin()));
	}
	where.assign(points, 0);
	sorted.assign(points, 0.0);
	Clear();
}

void NetworkSolver::Clear()
{
	values.assign(rows.size(), 0.0);
	diagonal.assign(order.size(), 0.0);
}

// Elimination. The equations are the same both ways and positive, so no rows have to be swapped.
void NetworkSolver::Solve(std::vector<double>& sums)
{
	const int count = static_cast<int>(order.size());
	for (int i = 0; i < count; ++i)
		sorted[i] = sums[order[i]];
	for (int i = 0; i < count; ++i)
		for (int k = starts[i]; k < starts[i + 1]; ++k)
		{
			if (values[k] == 0.0)
				continue;
			const int row = rows[k];
			const double factor = values[k] / diagonal[i];
			diagonal[row] -= factor * values[k];
			sorted[row] -= factor * sorted[i];
			if (k + 1 == starts[i + 1])
				continue;
			for (int m = starts[row]; m < starts[row + 1]; ++m)
				where[rows[m]] = m;
			for (int m = k + 1; m < starts[i + 1]; ++m)
				values[where[rows[m]]] -= factor * values[m];
		}
	for (int i = count; i-- > 0;)
	{
		for (int k = starts[i]; k < starts[i + 1]; ++k)
			sorted[i] -= values[k] * sorted[rows[k]];
		sorted[i] /= diagonal[i];
	}
	for (int i = 0; i < count; ++i)
		sums[order[i]] = sorted[i];
}
