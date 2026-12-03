
// src/skills/dep_graph.cpp

#include "skills/dep_graph.h"

#include <algorithm>
#include <functional>
#include <unordered_set>

bool DepGraph::add_node(const std::string& name) {
    // don't add the same node twice
    if (has_node(name)) {
        return false;
    }

    // make space for this node in both maps
    requires_.emplace(name, std::vector<std::string>{});
    required_by_.emplace(name, std::vector<std::string>{});
    return true;
}

bool DepGraph::add_edge(const std::string& from, const std::string& to) {
    // the source node has to exist
    auto it = requires_.find(from);
    if (it == requires_.end()) {
        return false;
    }

    // don't add the same edge twice
    if (std::find(it->second.begin(), it->second.end(), to) != it->second.end()) {
        return false;
    }

    // save the requirement and the reverse connection
    it->second.push_back(to);
    required_by_[to].push_back(from);
    return true;
}

bool DepGraph::has_node(const std::string& name) const {
    return requires_.find(name) != requires_.end();
}

std::size_t DepGraph::node_count() const noexcept {
    return requires_.size();
}

const std::vector<std::string>& DepGraph::requirements(const std::string& name) const {
    auto it = requires_.find(name);

    if (it == requires_.end()) {
        static const std::vector<std::string> empty;
        return empty;
    }

    return it->second;
}

bool DepGraph::order_from(const std::string& root,
                          std::vector<std::string>* out,
                          std::string* error) const {
    // check that the starting node exists
    if (!has_node(root)) {
        if (error) {
            *error = "unknown: " + root;
        }
        return false;
    }

    // 0 = white, 1 = gray, 2 = black
    std::unordered_map<std::string, int> color;
    std::vector<std::string> path;

    // visit requirements before adding the current node
    std::function<bool(const std::string&)> dfs =
        [&](const std::string& node) {
            color[node] = 1;
            path.push_back(node);

            for (const std::string& req : requirements(node)) {
                // report a requirement that doesn't exist
                if (!has_node(req)) {
                    if (error) {
                        *error = "missing: " + req + " (required by " + node + ")";
                    }
                    return false;
                }

                int state = color[req];

                // a gray node means we found a cycle
                if (state == 1) {
                    auto start = std::find(path.begin(), path.end(), req);

                    std::string message = "cycle: ";
                    for (auto it = start; it != path.end(); ++it) {
                        if (it != start) {
                            message += " -> ";
                        }
                        message += *it;
                    }

                    message += " -> " + req;

                    if (error) {
                        *error = message;
                    }
                    return false;
                }

                // visit nodes we haven't reached yet
                if (state == 0 && !dfs(req)) {
                    return false;
                }

                // black nodes are already finished
            }

            // this node is finished, so add it after its requirements
            path.pop_back();
            color[node] = 2;

            if (out) {
                out->push_back(node);
            }

            return true;
        };

	if(out){
		out->clear();
	}
    return dfs(root);
}

std::vector<std::string> DepGraph::dependents(const std::string& name) const {
    std::vector<std::string> result;
    std::unordered_set<std::string> seen;

    // don't let a cycle add the starting node to the result
    seen.insert(name);

    // process one distance level at a time
    std::vector<std::string> level = {name};

    while (!level.empty()) {
        std::vector<std::string> next_level;

        // keep names alphabetical within this level
        std::sort(level.begin(), level.end());

        for (const std::string& current : level) {
            auto it = required_by_.find(current);

            if (it == required_by_.end()) {
                continue;
            }

            for (const std::string& dependent : it->second) {
                if (seen.insert(dependent).second) {
                    next_level.push_back(dependent);
                }
            }
        }

        // add this level before moving farther away
        result.insert(result.end(), level.begin(), level.end());

        level = std::move(next_level);
    }

    // the starting name itself should not be included
    if (!result.empty() && result.front() == name) {
        result.erase(result.begin());
    }

    return result;
}
