// Finds the way between the checkpoints of the quest with the game's own rules of movement.
//
//   c++ -O2 -std=c++17 -o questpath tools/questpath.cpp
//   questpath GAMEDIR LEGS.txt [-v] [-w] [-l NAME] [-m MB]
//
// GAMEDIR is a language folder of the game (with STATIC and SAVEGAME). A leg is one line, its parts set apart by '|':
//
//   NAME | MAP X Y Z | MAP X Y Z | str N | keys Q Q ... | ignore SHAPE ... | world SAVEFILE | link MAP X Y Z MAP X Y Z WHY | recall MAP X Y Z
//
// The first three are the name, the start and the end; the rest may be left out, and "link" and "recall" may be repeated: a
// recall pad that the Avatar has seen, for the recall item to take them to from the start. A line that begins with "link" is a
// passage that a script makes; it holds for all legs after it. The world is the starting one, or that of a saved game. The map
// the Avatar stood on when they saved is not in NONFIXED.DAT: name a save made on another one.
//
// -w prints the way as well: each place where it turns, as X,Y,Z,MAP. -v tells of the legs that have one, too.
//
// The memory is limited to 1024 MB, or to what -m says; a search that needs more stops with an error.
//
// The search crosses maps through the teleporter eggs. It walks; steps up 8 units; climbs 16 to 72; falls less than 80 (more
// hurts); passes a locked door only with its key; and jumps no more cells than the Strength, or 14 straight ahead, which needs
// none. It jumps only where nothing else leads on, always the shortest jump left: the longest one it tells of is one that the
// way needs. It does not know levers, moving platforms, scripted walls and spells: a leg names these itself.
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <new>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
#if defined(__unix__)
#include <sys/resource.h>
#endif

typedef std::vector<unsigned char> Bytes;
enum { CELL = 32, GRID = 1024, HIGH = 40, PLAIN_JUMP = 14, GLOB = 2, EGG = 73, TELEPORTER = 508 };

static unsigned u16(const unsigned char *p) { return p[0] | p[1] << 8; }
static unsigned u32(const unsigned char *p) { return u16(p) | u16(p + 2) << 16; }

static Bytes readFile(const std::string &name)
{
	std::ifstream f(name, std::ios::binary);
	if (!f)
	{
		fprintf(stderr, "cannot read %s\n", name.c_str());
		exit(2);
	}
	return Bytes(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
}

// The parts of a flex file that starts at `at`.
static std::vector<Bytes> flex(const Bytes &d, size_t at = 0)
{
	std::vector<Bytes> parts(u32(&d[at + 0x54]));
	for (size_t i = 0; i < parts.size(); i++)
	{
		size_t o = at + u32(&d[at + 0x80 + 8 * i]), n = u32(&d[at + 0x84 + 8 * i]);
		if (o + n <= d.size())
			parts[i].assign(d.begin() + o, d.begin() + o + n);
	}
	return parts;
}

struct Kind { bool fixed, solid, land; int family, x, y, z; };
struct Thing { short z0, z1; bool solid, land; short shape, lock; };
struct Teleporter { int x, y, z, rx, ry, map, id; };

struct Node
{
	int m, x, y, z;
	uint64_t key() const { return uint64_t(m) << 40 | uint64_t(x) << 24 | uint64_t(y) << 8 | z; }
	static Node of(uint64_t k) { return Node{int(k >> 40), int(k >> 24 & 0xffff), int(k >> 8 & 0xffff), int(k & 0xff)}; }
};

struct Map
{
	// The things over each cell: those of cell c are things[first[c]] to things[first[c + 1]], without the last.
	struct Column
	{
		const Thing *b, *e;
		const Thing *begin() const { return b; }
		const Thing *end() const { return e; }
	};
	std::vector<std::pair<int, Thing>> loose;	// while the map is read
	std::vector<int> first;
	std::vector<Thing> things;
	Column col(int c) const { return Column{things.data() + first[c], things.data() + first[c + 1]}; }
	void pack()
	{
		first.assign(GRID * GRID + 1, 0);
		for (auto &l : loose)
			first[l.first + 1]++;
		for (int c = 0; c < GRID * GRID; c++)
			first[c + 1] += first[c];
		things.resize(loose.size());
		std::vector<int> at(first);
		for (auto &l : loose)
			things[at[l.first]++] = l.second;
		std::vector<std::pair<int, Thing>>().swap(loose);
	}
	std::vector<Teleporter> eggs;
	std::map<int, Node> dest;
};

struct World
{
	std::vector<Bytes> fixed, moving, globs;
	Bytes flags;
	std::map<int, std::unique_ptr<Map>> maps;

	World(const std::string &game, const std::string &save)
	{
		fixed = flex(readFile(game + "/STATIC/FIXED.DAT"));
		globs = flex(readFile(game + "/STATIC/GLOB.FLX"));
		flags = readFile(game + "/STATIC/TYPEFLAG.DAT");
		Bytes s = readFile(save.empty() ? game + "/SAVEGAME/U8SAVE.000" : save);
		const char name[] = "NONFIXED.DAT";
		auto at = std::search(s.begin(), s.end(), name, name + sizeof name - 1);
		unsigned char mark[16];
		memset(mark, 0x1a, sizeof mark);
		at = std::search(at, s.end(), mark, mark + sizeof mark);
		moving = flex(s, at - s.begin());
	}

	Kind kind(int shape) const
	{
		uint64_t v = 0;
		for (int i = 7; i >= 0; i--)
			v = v << 8 | flags[8 * shape + i];
		Kind k = {bool(v & 1), bool(v >> 1 & 1), bool(v >> 3 & 1), int(v >> 12 & 15), int(v >> 20 & 15), int(v >> 24 & 15), int(v >> 28 & 15)};
		if (!k.z && !k.fixed)
			k.z = 1;
		return k;
	}

	void add(Map &m, int x, int y, int z, int shape, int fl, int q) const
	{
		Kind k = kind(shape);
		int lock = -1;
		if ((k.family >= 3 && k.family <= 8 && k.family != 5) || !(k.solid || k.land))
			return;
		if (shape == 68 || shape == 69 || shape == 340 || shape == 342)
		{
			if (!(q & 1024))	// a door without a lock opens with a double click
				return;
			lock = q & 255;
		}
		else if (!k.fixed && k.x <= 2 && k.y <= 2)
			return;	// small and loose: moved, or walked round
		if (fl & 0x20)
			std::swap(k.x, k.y);
		Thing t = {short(z), short(z + k.z * 8), k.solid, k.land, short(shape), short(lock)};
		for (int a = std::max(0, (x - k.x * CELL + CELL) / CELL); a <= x / CELL && a < GRID; a++)
			for (int b = std::max(0, (y - k.y * CELL + CELL) / CELL); b <= y / CELL && b < GRID; b++)
				m.loose.push_back({a * GRID + b, t});
	}

	Map &map(int n)
	{
		std::unique_ptr<Map> &p = maps[n];
		if (p)
			return *p;
		p.reset(new Map);
		for (int part = 0; part < 2; part++)
		{
			const std::vector<Bytes> &all = part ? moving : fixed;
			if (n >= int(all.size()))
				continue;
			for (size_t i = 0; i + 16 <= all[n].size(); i += 16)
			{
				const unsigned char *r = &all[n][i];
				int x = u16(r), y = u16(r + 2), z = r[4], shape = u16(r + 5), frame = r[7], fl = u16(r + 8), q = u16(r + 10), npc = r[12], to = r[13];
				if (fl & 8)	// inside a container
					continue;
				if (shape == TELEPORTER)
				{
					if (frame)
						p->dest[q & 255] = Node{n, x, y, z};
					else
						p->eggs.push_back(Teleporter{x, y, z, (npc >> 4) * CELL, (npc & 15) * CELL, to, q & 255});
				}
				else if (shape == GLOB)
				{
					if (q >= int(globs.size()) || globs[q].size() < 2)
						continue;
					const Bytes &g = globs[q];
					for (unsigned k = 0; k < u16(&g[0]); k++)
					{
						const unsigned char *e = &g[2 + 6 * k];
						add(*p, (x & ~511) + 2 * e[0] + 1, (y & ~511) + 2 * e[1] + 1, z + e[2], u16(e + 3), 0, 0);
					}
				}
				else
					add(*p, x, y, z, shape, fl, q);
			}
		}
		p->pack();
		return *p;
	}
};

struct Link { Node from, to; std::string why; };
struct Leg { std::string name, save; Node from, to; int str = 12; std::set<int> keys, ignore; std::vector<Link> links; std::vector<Node> pads; };

struct Step { uint64_t from; int cost; short kind; };	// kind: below, a jump's length, or -1 - a link's number
enum { START = 0, WALK = 100, FALL, CLIMB, TELEPORT, RECALL };

struct Search
{
	World &w;
	const Leg &leg;
	std::unordered_map<uint64_t, Step> came;
	std::set<std::pair<int, int>> locks;

	Search(World &world, const Leg &l) : w(world), leg(l) {}

	bool passable(const Thing &t) const { return leg.ignore.count(t.shape) || (t.lock >= 0 && leg.keys.count(t.lock)); }

	bool free(int m, int cx, int cy, int z)
	{
		if (cx < 1 || cy < 1 || cx >= GRID || cy >= GRID)
			return false;
		const Map &map = w.map(m);
		for (int a = cx - 1; a <= cx; a++)
			for (int b = cy - 1; b <= cy; b++)
				for (const Thing &t : map.col(a * GRID + b))
					if (t.solid && t.z0 < z + HIGH && t.z1 > z && !passable(t))
					{
						if (t.lock >= 0)
							locks.insert({m, t.lock});
						return false;
					}
		return true;
	}

	// The heights where the Avatar can stand, the highest first: held up at two opposite corners, by floors that touch or are
	// at most 9 lower (a stair), with room above.
	int tops(int m, int cx, int cy, int out[], int most = 24)
	{
		int n = 0;
		if (cx < 1 || cy < 1 || cx >= GRID || cy >= GRID)
			return 0;
		const Map &map = w.map(m);
		int z[64], held[64], count = 0;
		for (int i = 0; i < 4; i++)
			for (const Thing &t : map.col((cx - (i & 1)) * GRID + cy - (i >> 1)))
				if (t.land && !leg.ignore.count(t.shape))
				{
					int k = 0;
					while (k < count && z[k] != t.z1)
						k++;
					if (k == count)
					{
						if (count == 64)
							continue;
						z[count] = t.z1;
						held[count++] = 0;
					}
					held[k] |= 1 << i;
				}
		for (int k = 0; k < count && n < most; k++)
		{
			int by = 0;
			for (int i = 0; i < count; i++)
				if (z[i] <= z[k] && z[i] >= z[k] - 9)
					by |= held[i];
			if (z[k] < 248 && ((by & 9) == 9 || (by & 6) == 6) && free(m, cx, cy, z[k]))
				out[n++] = z[k];
		}
		std::sort(out, out + n, std::greater<int>());
		return n;
	}

	bool nearest(const Node &p, Node &best)
	{
		int least = 1 << 30, t[24];
		for (int a = -6; a <= 6; a++)
			for (int b = -6; b <= 6; b++)
				for (int n = tops(p.m, p.x / CELL + a, p.y / CELL + b, t), i = 0; i < n; i++)
				{
					int d = 16 * std::max(abs(a), abs(b)) + abs(t[i] - p.z);
					if (abs(t[i] - p.z) <= 48 && d < least)
					{
						least = d;
						best = Node{p.m, p.x / CELL + a, p.y / CELL + b, t[i]};
					}
				}
		return least < 1 << 30;
	}

	// Is the way through the air free? A jump rises first, and takes up the difference in height over its second half.
	bool line(const Node &n, int x, int y, int z)
	{
		int far = std::max(abs(x - n.x), abs(y - n.y));
		for (int i = 0; i < far; i++)
			if (!free(n.m, n.x + int(double(x - n.x) * i / far + 1000.5) - 1000, n.y + int(double(y - n.y) * i / far + 1000.5) - 1000, std::max(n.z, 2 * i > far ? z : n.z) + 8))
				return false;
		return true;
	}

	bool run(std::vector<std::pair<Node, int>> &way)
	{
		typedef std::pair<int, uint64_t> Entry;
		std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open, jumps;
		Node s;
		if (!nearest(leg.from, s))
			return false;
		came[s.key()] = Step{0, 0, START};
		open.push({0, s.key()});
		for (const Node &p : leg.pads)
		{
			Node d;
			if (nearest(p, d) && !came.count(d.key()))
			{
				came[d.key()] = Step{s.key(), 400, RECALL};
				open.push({400, d.key()});
			}
		}
		for (;;)
		{
			while (!open.empty())
			{
				int cost = open.top().first;
				uint64_t k = open.top().second;
				open.pop();
				if (cost > came[k].cost)
					continue;
				Node n = Node::of(k);
				if (n.m == leg.to.m && abs(n.x - leg.to.x / CELL) <= 4 && abs(n.y - leg.to.y / CELL) <= 4 && abs(n.z - leg.to.z) <= 40)
				{
					for (;; k = came[k].from)
					{
						way.insert(way.begin(), {Node::of(k), came[k].kind});
						if (came[k].kind == START)
							return true;
					}
				}
				auto go = [&](const Node &t, int more, int kind)
				{
					auto at = came.find(t.key());
					if (at != came.end() && at->second.cost <= cost + more)
						return;
					came[t.key()] = Step{k, cost + more, short(kind)};
					open.push({cost + more, t.key()});
				};
				bool edge = false;
				int t[24];
				for (int dx = -1; dx <= 1; dx++)
					for (int dy = -1; dy <= 1; dy++)
					{
						if (!dx && !dy)
							continue;
						int c = tops(n.m, n.x + dx, n.y + dy, t), i = 0;
						while (i < c && t[i] > n.z + 8)
							i++;
						if (i < c && n.z - t[i] < 80 && (t[i] >= n.z - 8 || free(n.m, n.x + dx, n.y + dy, n.z)))
							go(Node{n.m, n.x + dx, n.y + dy, t[i]}, abs(t[i] - n.z) <= 8 ? 1 : 4, abs(t[i] - n.z) <= 8 ? WALK : FALL);
						if (i == c || t[i] < n.z - 8)
							edge = true;
						for (int far = 1; far <= 2; far++)	// a climb goes up on the spot, then forward
							for (c = tops(n.m, n.x + dx * far, n.y + dy * far, t), i = 0; i < c; i++)
								if (t[i] - n.z >= 16 && t[i] - n.z <= 72 && free(n.m, n.x, n.y, t[i]))
									go(Node{n.m, n.x + dx * far, n.y + dy * far, t[i]}, 40, CLIMB);
					}
				int x = n.x * CELL + 31, y = n.y * CELL + 31;
				Node d;
				for (size_t i = 0; i < leg.links.size(); i++)
				{
					const Node &a = leg.links[i].from;
					if (a.m == n.m && abs(a.x - x) <= 128 && abs(a.y - y) <= 128 && abs(a.z - n.z) <= 40 && nearest(leg.links[i].to, d))
						go(d, 40, -1 - int(i));
				}
				for (const Teleporter &e : w.map(n.m).eggs)
					if (abs(e.x - x) <= e.rx + 16 && abs(e.y - y) <= e.ry + 16 && abs(e.z - n.z) <= 48)
					{
						const std::map<int, Node> &to = w.map(e.map).dest;
						auto at = to.find(e.id);
						if (at != to.end() && nearest(at->second, d))
							go(d, 4, TELEPORT);
					}
				if (edge)
					jumps.push({2, k});
			}
			bool hit = false;
			while (!jumps.empty() && !hit)
			{
				int far = jumps.top().first;
				uint64_t k = jumps.top().second;
				Node n = Node::of(k);
				int t[24], best = 1 << 30;
				jumps.pop();
				Node land = {};
				for (int a = -far; a <= far; a++)
					for (int b = -far; b <= far; b++)
					{
						if (std::max(abs(a), abs(b)) != far || abs(a) + abs(b) >= best)
							continue;
						if (far > leg.str && !(!a || !b || abs(a) == abs(b)))
							continue;
						if (abs(a - b) * 8 > 150 || (a + b) * 4 < -110 || (a + b) * 4 > 80)
							continue;	// off the screen: cannot be clicked
						for (int c = tops(n.m, n.x + a, n.y + b, t), i = 0; i < c; i++)
							if (t[i] >= n.z - 72 && t[i] <= n.z + 24 && !came.count(Node{n.m, n.x + a, n.y + b, t[i]}.key()) && line(n, n.x + a, n.y + b, t[i]))
							{
								best = abs(a) + abs(b);
								land = Node{n.m, n.x + a, n.y + b, t[i]};
								break;
							}
					}
				hit = best < 1 << 30;
				if (hit)
				{
					int cost = came[k].cost + 60 + 5 * far;
					came[land.key()] = Step{k, cost, short(far)};
					open.push({cost, land.key()});
				}
				if (far + !hit <= std::max(leg.str, int(PLAIN_JUMP)))
					jumps.push({far + !hit, k});
			}
			if (!hit)
				return false;
		}
	}
};

static std::string place(const Node &n)
{
	char s[64];
	sprintf(s, "(%d,%d,%d,%d)", n.x * CELL + 31, n.y * CELL + 31, n.z, n.m);
	return s;
}

static Link parseLink(std::istream &s)
{
	Link l;
	s >> l.from.m >> l.from.x >> l.from.y >> l.from.z >> l.to.m >> l.to.x >> l.to.y >> l.to.z;
	std::getline(s >> std::ws, l.why);
	l.why.erase(l.why.find_last_not_of(' ') + 1);
	return l;
}

static Leg parse(const std::string &line)
{
	Leg leg;
	std::stringstream parts(line);
	std::string part;
	for (int i = 0; std::getline(parts, part, '|'); i++)
	{
		std::stringstream s(part);
		if (i == 0)
		{
			size_t a = part.find_first_not_of(' '), b = part.find_last_not_of(' ');
			leg.name = part.substr(a, b - a + 1);
		}
		else if (i <= 2)
		{
			Node &n = i == 1 ? leg.from : leg.to;
			s >> n.m >> n.x >> n.y >> n.z;
		}
		else
		{
			std::string word;
			int v;
			s >> word;
			if (word == "str")
				s >> leg.str;
			else if (word == "world")
				s >> leg.save;
			else if (word == "recall")
			{
				Node n;
				s >> n.m >> n.x >> n.y >> n.z;
				leg.pads.push_back(n);
			}
			else if (word == "link")
				leg.links.push_back(parseLink(s));
			else
				while (s >> v)
					(word == "keys" ? leg.keys : leg.ignore).insert(v);
		}
	}
	return leg;
}

static int run(int argc, char **argv)
{
	bool all = false, turns = false;
	std::string only;
	int megabytes = 1024;
	for (int i = 3; i < argc; i++)
		if (!strcmp(argv[i], "-v"))
			all = true;
		else if (!strcmp(argv[i], "-w"))
			turns = true;
		else if (!strcmp(argv[i], "-l") && i + 1 < argc)
			only = argv[++i];
		else if (!strcmp(argv[i], "-m") && i + 1 < argc)
			megabytes = atoi(argv[++i]);
	if (argc < 3)
	{
		fprintf(stderr, "questpath GAMEDIR LEGS.txt [-v] [-w] [-l NAME] [-m MB]\n");
		return 2;
	}
#if defined(__unix__)
	rlimit most = {rlim_t(megabytes) << 20, rlim_t(megabytes) << 20};
	setrlimit(RLIMIT_AS, &most);
#endif
	std::ifstream f(argv[2]);
	std::string line, save = "?";
	std::unique_ptr<World> world;
	std::vector<Link> passages;
	int legs = 0, bad = 0;
	while (std::getline(f, line))
	{
		if (line.empty() || line[0] == '#')
			continue;
		if (!line.compare(0, 5, "link "))
		{
			std::stringstream l(line.substr(5));
			passages.push_back(parseLink(l));
			continue;
		}
		Leg leg = parse(line);
		leg.links.insert(leg.links.end(), passages.begin(), passages.end());
		if (leg.name.compare(0, only.size(), only))
			continue;
		if (leg.save != save)
			world.reset(new World(argv[1], save = leg.save));
		legs++;
		Search s(*world, leg);
		std::vector<std::pair<Node, int>> way;
		if (!s.run(way))
		{
			std::set<int> maps;
			Node best = {};
			int least = 1 << 30;
			for (auto &c : s.came)
			{
				Node n = Node::of(c.first);
				maps.insert(n.m);
				int d = std::max(abs(n.x - leg.to.x / CELL), abs(n.y - leg.to.y / CELL)) * 8 + abs(n.z - leg.to.z);
				if (n.m == leg.to.m && d < least)
				{
					least = d;
					best = n;
				}
			}
			printf("NO  %s: %zu places, maps", leg.name.c_str(), s.came.size());
			for (int m : maps)
				printf(" %d", m);
			printf("; nearest %s; locks met", least < 1 << 30 ? place(best).c_str() : "none");
			for (auto &l : s.locks)
				printf(" %d(map %d)", l.second, l.first);
			printf("\n");
			bad++;
		}
		else
		{
			int climbs = 0, jumps = 0, longest = 0;
			if (turns)
				for (size_t i = 0; i < way.size(); i++)
				{
					const Node &n = way[i].first;
					if (i && i + 1 < way.size())
					{
						const Node &a = way[i - 1].first, &b = way[i + 1].first;
						if (a.m == n.m && b.m == n.m && n.x - a.x == b.x - n.x && n.y - a.y == b.y - n.y)
							continue;
					}
					printf("%s\n", place(n).c_str());
				}
			std::string maps = std::to_string(way[0].first.m), notes;
			for (size_t i = 1; i < way.size(); i++)
			{
				int k = way[i].second;
				if (way[i].first.m != way[i - 1].first.m)
					maps += "-" + std::to_string(way[i].first.m);
				climbs += k == CLIMB;
				if (k > 0 && k < WALK)
				{
					jumps++;
					longest = std::max(longest, k);
				}
				if (k == RECALL)
					notes += "; recall to map " + std::to_string(way[i].first.m);
				if (k < 0)
					notes += "; " + leg.links[-1 - k].why;
				if (all && k < WALK + 0)
					notes += "\n        " + (k < 0 ? leg.links[-1 - k].why : "jump " + std::to_string(k)) + " " + place(way[i - 1].first) + " -> " + place(way[i].first);
				else if (all && k == CLIMB)
					notes += "\n        climb " + place(way[i - 1].first) + " -> " + place(way[i].first);
			}
			printf("ok  %s: %zu steps, maps %s, climbs %d, jumps %d", leg.name.c_str(), way.size() - 1, maps.c_str(), climbs, jumps);
			if (jumps)
				printf(" (longest %d)", longest);
			printf("%s\n", notes.c_str());
		}
		fflush(stdout);
	}
	printf("%d of %d legs have a way\n", legs - bad, legs);
	return bad != 0;
}

int main(int argc, char **argv)
{
	try
	{
		return run(argc, argv);
	}
	catch (const std::bad_alloc &)
	{
		fprintf(stderr, "questpath: the search needs more memory than allowed (-m)\n");
		return 3;
	}
}
