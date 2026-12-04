# Final Project Design Log

**Author:** Shradha Bhatia **P2 code used:** My own **P3 code used:** Instructor reference

**Tools used:** I used ChatGPT and Claude as study aides. These study aids would explain data structures and their associated algorithms. The two would explain the complexity of the algorithm, explain the compilation issues, and help me figure out why my code would not compile. The tools would explain my own code, review code that I had written before, and also help generate ideas for possible test cases. While the AI tools would give me suggestions, all of the code and the tests were written by me. I used CMake and CTest for building and testing, Git and GitHub for version control.

## 1. LRU cache: why get and put are O(1)

A hash map provides fast lookups, while a doubly linked list maintains recency order. Combining them avoids having to search through the list.

Consider a list starting with A, followed by B, C and D. When calling `get(C)`, B's `next` points to D and D's `prev` points to B. C's `prev` becomes null, C's `next` points to A, A's `prev` points to C, and `head_` points to C. The tail stays the same.

Continuing from the list C, A, B, D, inserting E into the full cache requires evicting D. B's `next` becomes null and `tail_` points to B. D is removed from the map and deleted. E's `prev` is null, E's `next` points to C, C's `prev` points to E, and `head_` points to E. E's address is then saved in the map. For capacity one, both head and tail are reset before pointing to the new node.

Both operations take expected O(1) time because map operations take expected constant time and the number of pointer changes does not depend on the length of the list.

## 2. Heap and top_k

The reason a min-heap works well for finding the k largest elements is that the smallest element among the current candidates is the one that needs to be replaced first. Since it is already at the root, there is no need to search for it. If a new element is smaller than or equal to the root, it can be ignored. Otherwise, it replaces the root.

The heap holds at most k elements, so each insertion or removal takes O(log k) time, excluding occasional allocation costs. Since there are n elements to process, the overall time complexity is O(n log k) for k greater than one. This avoids the O(n log n) cost of sorting all n elements.

For 100,000 elements with k = 10, top_k took 5.05767 ms while a full sort took 46.7318 ms. The heap was about 9.24 times faster.

## 3. BST height

The main limitation of an unbalanced BST is that its performance depends on the insertion order and not just how many records are stored. In both experiments, there were 1,000 IDs. When the IDs were inserted sequentially, the tree grew to a height of 1,000 because every new node was added to the right of the previous one. When the insertion order was shuffled, the height dropped to 21.

This affects `find()` because searching through the sequential tree could require visiting every node, making the worst-case time complexity O(n). This matters for a memory index because IDs are often assigned in increasing order. An AVL tree would solve this problem by maintaining balance during insertions and deletions, keeping the search time O(log n).

## 4. Three colors in DFS

A single visited flag cannot tell the difference between a node that is still being explored and one that has already been processed. Consider a dependency graph where A depends on B and C, and both B and C depend on D.

DFS first visits A, B and D before going back to explore C. When C reaches D, D has already been visited. If every visited node is treated as part of a cycle, the algorithm would incorrectly report one. On the other hand, simply skipping every visited node could cause an actual cycle to be missed.

This is why three colors are needed. White marks unvisited nodes, gray marks nodes on the current recursive path, and black marks nodes that have been fully processed. Encountering a gray node indicates a cycle, while encountering a black node means the dependency has already been handled.

## 5. Inverted index vs. linear scan

A linear scan reads and tokenizes every document for each query, while an inverted index only needs to look at the posting lists for the query's words.

| Documents | Index (ms/query) | Linear (ms/query) |
|---|---:|---:|
| 100 | 0.149115 | 1.09151 |
| 1,000 | 1.04033 | 10.7432 |
| 5,000 | 4.71005 | 54.0611 |

The speedup increased from 7.32 times to 11.48 times. When the number of documents increased by 50 times, the index search time increased by about 31 times, showing that it still grows but more slowly than the linear scan in these experiments.

Although I did not measure index construction time or memory usage, the extra storage seems like a reasonable trade-off for a skill library that is searched repeatedly.

## 6. Threat model

The default policy chain determines whether a command is allowed to execute. ArgumentPatternPolicy blocks prohibited patterns, AllowlistPolicy blocks unapproved executables, ConfirmPolicy requires approval for certain commands, and RateLimitPolicy prevents excessive requests. However, the policy chain checks the command rather than what the program does internally. An allowed python3 script could delete files even if a direct deletion command would be blocked. This is why the policy chain should be one layer of defense alongside sandboxing and operating system controls.

## 7. What I would design differently

One thing I would change is using an AVL tree instead of an unbalanced BST for the memory index. The difference between the heights of 1,000 and 21 in my experiments shows how much insertion order can affect performance. Although AVL balancing would make insertion and deletion more complicated, I think the extra work would be worth it for more consistent search performance. I would also compare the search times of both trees to see how much of a difference balancing actually makes.
