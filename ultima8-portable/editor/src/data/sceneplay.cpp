#include "data/sceneplay.h"

#include <QObject>
#include <QPoint>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <climits>
#include <queue>

#include "data/anims.h"

// By direction, 0 up and right on the screen (u8/dist.c).
static const int stepX[8] = {0, 1, 1, 1, 0, -1, -1, -1}, stepY[8] = {-1, -1, 0, 1, 1, 1, 0, -1};
enum { Walks = 0, Stands = 2, Square = 32, LineLetters = 32, PageLines = 5, MostSquares = 40000 };

ScenePlay::ScenePlay(const World &world, const Scene &scene, int from, int map) : world_(world), scene_(scene)
{
	Anims::All all;
	QString error;
	if (!Anims::read(world.media(QStringLiteral("STATIC/ANIM.DAT")), &all, &error))
		problem_ = QObject::tr("The game's animations cannot be read: %1").arg(error);
	anims_ = all;
	// AVATAR.DAT: how fast speech goes, 0 in a game never begun, which starts with 5.
	if (const QByteArray a = world.avatarData(); a.size() > 55 && a[55] > 0)
		textSpeed_ = std::min(9, int(a[55]));

	for (int m : world.mapNumbers())
	{
		const auto &items = world.map(m).items;
		for (size_t i = 0; i < items.size(); i++)
			if (const MapItem &it = items[i]; !it.deleted && it.source == MapItem::Npc && it.parent < 0 && it.record > 0 && it.record < 256)
			{
				Actor a;
				a.item = int(i);
				a.home = a.map = m;
				a.now = it;
				a.dir = dirOf(it);
				actors_.insert(it.record, a);
			}
	}
	const auto eggs = Scenes::eggs(world, scene.classId);
	// Where most of those who take part are, for a scene that nothing on a map starts.
	QMap<int, int> on;
	for (const SceneStep &s : scene.steps)
		if (SceneStep::hasWho(s.kind) && s.who > 1 && actors_.contains(s.who))
			on[actors_[s.who].map]++;
	map_ = map;
	for (auto o = on.cbegin(); o != on.cend(); ++o)
		if (o.value() == *std::max_element(on.cbegin(), on.cend()))
		{
			map_ = o.key();
			break;
		}
	if (!eggs.isEmpty())
		map_ = eggs.first().first;
	if (map_ < 0)
		problem_ = QObject::tr("It is not known on which map this scene plays: open that map first.");
	// The Avatar starts it by coming to its egg.
	if (Actor *a = actor(1); a && map_ >= 0)
	{
		bool near = false;
		for (const auto &e : eggs)
		{
			const MapItem &egg = world.map(e.first).items[e.second];
			near |= e.first == a->map && std::abs(egg.x - a->now.x) <= EggInfo::xRange(egg) * Square
				&& std::abs(egg.y - a->now.y) <= EggInfo::yRange(egg) * Square;
		}
		if (!eggs.isEmpty() && !near)
		{
			const MapItem &egg = world.map(map_).items[eggs.first().second];
			a->map = map_;
			a->now.x = egg.x;
			a->now.y = egg.y;
			a->now.z = egg.z;
		}
		else if (eggs.isEmpty() && a->map != map_)
			for (const SceneStep &s : scene.steps)
				if (SceneStep::hasWho(s.kind) && s.who > 1 && actors_.contains(s.who) && actors_[s.who].map == map_)
				{
					// Beside the first who does something there.
					const MapItem &other = actors_[s.who].now;
					a->map = map_;
					a->now.x = uint16_t(other.x + 2 * Square);
					a->now.y = uint16_t(other.y + 2 * Square);
					a->now.z = other.z;
					break;
				}
		stand(*a, a->dir);
	}
	follow();
	for (at_ = 0; at_ < std::min(from, int(scene_.steps.size())); at_++)
		if (!passes(at_))
			done(scene_.steps[at_]);
	skipped_.clear();
	heard_.clear();
}

ScenePlay::Actor *ScenePlay::actor(int who)
{
	const auto a = actors_.find(who);
	return a == actors_.end() ? nullptr : &a.value();
}

// The way a standing character looks, by the picture it shows.
int ScenePlay::dirOf(const MapItem &it) const
{
	const QByteArray stands = anim(it.shape, Stands);
	for (int d = 0; d < Anims::Directions; d++)
		for (int n = 0; n < Anims::steps(stands); n++)
			if (const Anims::Step s = Anims::step(stands, d, n); s.frame == it.frame && s.flipped == it.flipped())
				return d;
	return 4;
}

void ScenePlay::skip(int index, const QString &why)
{
	if (!skipped_.contains(index))
		skipped_.insert(index, why);
}

// The lines that begin and end blocks. True when there is nothing more to do for the step.
bool ScenePlay::passes(int index)
{
	const SceneStep &s = scene_.steps[index];
	const QString t = s.text.trimmed();
	const bool closes = s.kind == SceneStep::Code && t.startsWith(QLatin1Char('}'));
	if (untilDepth_ >= 0)
	{
		if (!closes || s.depth > untilDepth_)
		{
			if (Scenes::says(s))
				skip(index, QObject::tr("in the other branch of an if"));
			return true;
		}
		untilDepth_ = -1;
	}
	if (!closes)
		return false;
	if (t.contains(QLatin1String("else")))
		untilDepth_ = s.depth;
	return true;
}

static void place(MapItem &it, int x, int y, int z)
{
	it.x = uint16_t(std::clamp(x, 0, 0x7fff));
	it.y = uint16_t(std::clamp(y, 0, 0x7fff));
	it.z = uint8_t(std::clamp(z, 0, 0xfa));
}

// Direction to a place, an eighth of the way round each (u8/dist.c).
static int dirTo(int dx, int dy)
{
	const int ax = std::abs(dx), ay = std::abs(dy);
	const int sx = ax * 2 < ay ? 0 : dx > 0 ? 1 : -1, sy = ay * 2 < ax ? 0 : dy > 0 ? 1 : -1;
	for (int d = 0; d < 8; d++)
		if (stepX[d] == sx && stepY[d] == sy)
			return d;
	return 4;
}

void ScenePlay::stand(Actor &a, int dir)
{
	a.dir = dir & 7;
	const QByteArray stands = anim(a.now.shape, Stands);
	if (Anims::steps(stands) == 0)
		return;
	const Anims::Step s = Anims::step(stands, a.dir, 0);
	a.now.frame = uint16_t(s.frame);
	a.now.flags = uint16_t(s.flipped ? a.now.flags | FlagFlipped : a.now.flags & ~FlagFlipped);
}

void ScenePlay::done(const SceneStep &s)
{
	Actor *a = SceneStep::hasWho(s.kind) ? actor(s.who) : nullptr;
	switch (s.kind)
	{
	case SceneStep::Walk:
		if (a)
		{
			const int d = dirTo(s.x - a->now.x, s.y - a->now.y);
			place(a->now, s.x, s.y, s.z);
			stand(*a, d);
		}
		break;
	case SceneStep::Place:
		if (a)
		{
			place(a->now, s.x, s.y, s.z);
			if (s.map >= 0)
				a->map = s.map;
			if (s.who == 1)
				map_ = a->map;
		}
		break;
	case SceneStep::Turn:
		if (a)
		{
			const Actor *to = s.a < 0 ? actor(s.b) : nullptr;
			stand(*a, to ? dirTo(to->now.x - a->now.x, to->now.y - a->now.y) : s.a < 0 ? a->dir : s.a);
		}
		break;
	case SceneStep::CameraTo:
		camOn_ = 0;
		cam_[0] = s.x;
		cam_[1] = s.y;
		cam_[2] = s.z;
		break;
	case SceneStep::CameraOn:
		camOn_ = a ? s.who : camOn_;
		break;
	case SceneStep::FadeOut:
		faded_ = FadeTicks;
		white_ = s.a;
		break;
	case SceneStep::FadeIn:
		faded_ = 0;
		break;
	default:
		break;
	}
	follow();
}

void ScenePlay::follow()
{
	if (const Actor *a = camOn_ ? actor(camOn_) : nullptr; a && a->map == map_)
	{
		// The middle of who it is on (Camera::position).
		const TypeInfo &t = world_.shapes().type(a->now.shape);
		cam_[0] = std::max(0, a->now.x - t.xSize * 4);
		cam_[1] = std::max(0, a->now.y - t.ySize * 4);
		cam_[2] = std::min(255, a->now.z + t.zSize * 4);
	}
}

// The squares from where a is to x, y, round what is solid; straight on when there is no way.
QVector<ScenePlay::Hop> ScenePlay::way(const Actor &a, int x, int y) const
{
	struct Node
	{
		int cost = INT_MAX, from = -1, z = 0;
		bool closed = false;
	};
	const QPoint start(a.now.x, a.now.y);
	const int gx = int(std::lround((x - start.x()) / double(Square))), gy = int(std::lround((y - start.y()) / double(Square)));
	QVector<Hop> out;
	auto straight = [&] {
		QPoint at(0, 0);
		while (at != QPoint(gx, gy))
		{
			const QPoint by(std::clamp(gx - at.x(), -1, 1), std::clamp(gy - at.y(), -1, 1));
			at += by;
			out << Hop{by.x(), by.y(), -1};
		}
		return out;
	};
	enum { Side = 201, Middle = 100 };
	if (std::abs(gx) >= Middle - 10 || std::abs(gy) >= Middle - 10 || a.map < 0)
		return straight();

	// Only what is near, and looked at once a square.
	QVector<Node> grid(Side * Side);
	auto place = [](int cx, int cy) { return (cy + Middle) * Side + cx + Middle; };
	auto left = [&](int cx, int cy) {
		const int dx = std::abs(gx - cx), dy = std::abs(gy - cy);
		return 10 * std::max(dx, dy) + 4 * std::min(dx, dy);
	};
	const TypeInfo &t = world_.shapes().type(a.now.shape);
	const auto &items = world_.map(a.map).items;
	const int reach = (std::max(std::abs(gx), std::abs(gy)) + 12) * Square + 1024;
	struct Box
	{
		int x0, x1, y0, y1, z0, z1;
		bool solid;
	};
	QVector<Box> boxes;
	for (const MapItem &it : items)
	{
		if (!it.onMap() || it.source == MapItem::Npc || std::abs(it.x - start.x()) > reach || std::abs(it.y - start.y()) > reach)
			continue;
		const TypeInfo &i = world_.shapes().type(it.shape);
		if (!i.solid && !i.land)
			continue;
		const int xd = it.flipped() ? i.worldY() : i.worldX(), yd = it.flipped() ? i.worldX() : i.worldY();
		boxes << Box{it.x - xd, it.x, it.y - yd, it.y, it.z, it.z + i.worldZ(), i.solid};
	}
	auto step = [&](int cx, int cy, int z) {
		const int px = start.x() + cx * Square, py = start.y() + cy * Square;
		int best = -1;
		for (const Box &b : boxes)
		{
			if (b.x1 <= px - t.worldX() || b.y1 <= py - t.worldY() || b.x0 >= px || b.y0 >= py)
				continue;
			if (b.z1 <= z + 8)
				best = std::max(best, b.z1 >= z - 24 ? b.z1 : -1);
			else if (b.solid && b.z0 < z + t.worldZ())
				return -1;
		}
		return best;
	};
	std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<>> open;
	grid[place(0, 0)] = {0, -1, a.now.z, false};
	open.push({left(0, 0), place(0, 0)});
	const int goal = place(gx, gy);
	int looked = 0;
	while (!open.empty() && looked < MostSquares)
	{
		const int n = open.top().second;
		open.pop();
		if (grid[n].closed)
			continue;
		grid[n].closed = true;
		if (n == goal)
			break;
		const int cx = n % Side - Middle, cy = n / Side - Middle;
		for (int d = 0; d < 8; d++)
		{
			const int nx = cx + stepX[d], ny = cy + stepY[d];
			if (std::abs(nx) > std::abs(gx) + 40 || std::abs(ny) > std::abs(gy) + 40 || std::abs(nx) > Middle || std::abs(ny) > Middle)
				continue;
			Node &to = grid[place(nx, ny)];
			const int cost = grid[n].cost + (stepX[d] && stepY[d] ? 14 : 10);
			if (to.closed || cost >= to.cost)
				continue;
			looked++;
			const int z = step(nx, ny, grid[n].z);
			if (z < 0)
				continue;
			to = {cost, n, z, false};
			open.push({cost + left(nx, ny), place(nx, ny)});
		}
	}
	if (!grid[goal].closed)
		return straight();
	for (int n = goal; grid[n].from >= 0; n = grid[n].from)
		out.prepend(Hop{n % Side - grid[n].from % Side, n / Side - grid[n].from / Side, grid[n].z});
	return out;
}

QStringList ScenePlay::pagesOf(const QString &text, int *ticks) const
{
	// Item::bark: seconds a page, by the length of all of it.
	const int lines = std::max(1, int(text.size()) / LineLetters);
	*ticks = std::max(1, (9 - textSpeed_ + 2) * lines >> 1) * TicksASecond;
	QStringList pages;
	QString line, page;
	int n = 0;
	auto endLine = [&] {
		page += (page.isEmpty() ? QString() : QStringLiteral(" ")) + line.trimmed();
		line.clear();
		if (++n == PageLines)
		{
			pages << std::exchange(page, QString());
			n = 0;
		}
	};
	for (const QString &word : text.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts))
	{
		if (!line.isEmpty() && line.size() + 1 + word.size() > LineLetters)
			endLine();
		line += (line.isEmpty() ? QString() : QStringLiteral(" ")) + word;
	}
	if (!line.isEmpty())
		endLine();
	if (!page.isEmpty())
		pages << page;
	return pages;
}

void ScenePlay::take(const SceneStep &s, int index)
{
	if (SceneStep::hasWho(s.kind))
	{
		if (s.who < 0)
			return skip(index, QObject::tr("who does it (%1) is known only in the game").arg(s.by));
		const Actor *a = actor(s.who);
		if (!a)
			return skip(index, QObject::tr("there is no character %1 in the saved game").arg(s.who));
		if (s.kind != SceneStep::Place && a->map != map_)
			return skip(index, QObject::tr("character %1 is on another map").arg(s.who));
	}
	Job job;
	job.step = s;
	job.waited = s.wait || !SceneStep::canWait(s.kind);
	switch (s.kind)
	{
	case SceneStep::Walk:
	{
		Actor &a = *actor(s.who);
		job.path = way(a, s.x, s.y);
		break;
	}
	case SceneStep::Place:
	{
		// A game's own scene may not say the map.
		done(s);
		return;
	}
	case SceneStep::Animate:
		if (Anims::steps(anim(actor(s.who)->now.shape, s.a)) == 0)
			return skip(index, QObject::tr("the character's shape has no such animation"));
		job.left = std::max(1, s.b);
		break;
	case SceneStep::Say:
		job.pages = pagesOf(s.text, &job.still);
		if (job.pages.isEmpty())
			return;
		job.left = job.still;
		break;
	case SceneStep::Wait:
		job.left = std::max(0, s.a * 3);
		break;
	case SceneStep::CameraTo:
	case SceneStep::CameraOn:
	{
		int to[3] = {s.x, s.y, s.z};
		if (s.kind == SceneStep::CameraOn)
		{
			const MapItem &it = actor(s.who)->now;
			to[0] = it.x;
			to[1] = it.y;
			to[2] = std::min(255, it.z + 20);
		}
		camOn_ = 0;
		// ScrollProcessPlusPlus: faster and faster, then slower.
		scroll_ = {};
		for (int i = 0; i < 3; i++)
		{
			const int d = to[i] - cam_[i];
			scroll_.d[i] = std::abs(d);
			scroll_.s[i] = d > 0 ? 1 : d < 0 ? -1 : 0;
			scroll_.err[i] = 0;
		}
		scroll_.steps = std::max({scroll_.d[0], scroll_.d[1], scroll_.d[2]});
		scroll_.speed = 1;
		scroll_.most = std::max(1, s.a * 3) << 2;
		if (scroll_.most > 0x400)
			scroll_.most = 0x40;
		break;
	}
	case SceneStep::FadeOut:
		white_ = s.a;
		break;
	case SceneStep::Music:
	case SceneStep::Sound:
		heard_ << Heard{s.kind == SceneStep::Music, s.a};
		return;
	case SceneStep::SetFlag:
		return;
	case SceneStep::Code:
		if (Scenes::says(s))
			skip(index, QObject::tr("usecode, which only the game runs"));
		return;
	default:
		break;
	}
	jobs_ << job;
}

// The next picture of an animation: AnimPrimitive::process. False when it has ended.
bool ScenePlay::animate(Actor &a, Motion &m, int *moved, int *rise)
{
	*moved = *rise = 0;
	if (m.wait > 0)
	{
		m.wait--;
		return true;
	}
	const QByteArray data = anim(a.now.shape, m.set);
	const int frames = Anims::steps(data);
	if (frames == 0)
		return false;
	const uint8_t flags = uint8_t(data[1]);
	const bool twoStep = flags & 1, looping = flags & 4;
	Legs &legs = legs_[a.now.record];
	int frame;
	if (!m.started)
	{
		m.started = true;
		if (twoStep)
			m.frame = legs.first ? (looping ? frames - 1 : 0) : frames >> 1;
		else
			m.frame = looping && legs.last == m.set ? 1 : 0;
		legs.last = m.set;
		frame = m.frame;
	}
	else
		frame = m.frame + 1;
	if (twoStep)
	{
		if (legs.first)
		{
			if ((frame == frames >> 1 && frames != 3) || (frame == 2 && frames == 3))
			{
				legs.first = false;
				return false;
			}
			if (frame == frames)
				frame = looping ? 1 : 0;
		}
		else if (looping && frame == frames - 1)
		{
			legs.first = true;
			return false;
		}
	}
	if (frame >= frames)
	{
		if (frames != 1)
			legs.first = true;
		return false;
	}
	m.frame = frame;
	const Anims::Step s = Anims::step(data, m.dir, frame);
	a.dir = m.dir;
	a.now.frame = uint16_t(s.frame);
	a.now.flags = uint16_t(s.flipped ? a.now.flags | FlagFlipped : a.now.flags & ~FlagFlipped);
	*moved = s.distance * 4;
	*rise = s.dz;
	if (s.sound)
		heard_ << Heard{false, s.sound};
	m.wait = uint8_t(data[2]) & 15;
	return true;
}

// An eighth of a turn, the shorter way round; false once it looks where it should.
bool ScenePlay::turned(Actor &a, Job &job)
{
	const Actor *to = job.step.a < 0 ? actor(job.step.b) : nullptr;
	const int want = to ? dirTo(to->now.x - a.now.x, to->now.y - a.now.y) : job.step.a < 0 ? a.dir : job.step.a & 7;
	if (job.still > 0)
	{
		job.still--;
		return true;
	}
	if (a.dir == want)
		return false;
	stand(a, a.dir + ((want - a.dir + 8) % 8 <= 4 ? 1 : 7));
	job.still = 3;		// the animation, and 4 ticks of 60 a second
	return true;
}

bool ScenePlay::scroll(Job &)
{
	if (scroll_.steps - scroll_.step < scroll_.speed)
		scroll_.speed = std::max(1, scroll_.speed >> 1);
	else if (scroll_.speed < scroll_.most)
		scroll_.speed = std::min(scroll_.speed * 2, scroll_.most);
	for (int i = 0; i < scroll_.speed; i++)
	{
		if (++scroll_.step > scroll_.steps)
			return false;
		for (int k = 0; k < 3; k++)
		{
			scroll_.err[k] += scroll_.d[k];
			if (scroll_.err[k] >= scroll_.steps)
			{
				scroll_.err[k] -= scroll_.steps;
				cam_[k] += scroll_.s[k];
			}
		}
	}
	return true;
}

bool ScenePlay::run(Job &job)
{
	const SceneStep &s = job.step;
	Actor *a = SceneStep::hasWho(s.kind) ? actor(s.who) : nullptr;
	int moved, rise;
	switch (s.kind)
	{
	case SceneStep::Walk:
	{
		while (!job.path.isEmpty())
		{
			if (job.motion.set < 0)
			{
				job.motion = Motion();
				job.motion.set = Walks;
				job.motion.dir = dirTo(job.path.first().dx, job.path.first().dy);
			}
			if (Anims::steps(anim(a->now.shape, Walks)) == 0)
				break;		// it cannot walk: it is there
			if (!animate(*a, job.motion, &moved, &rise))
			{
				job.motion = Motion();
				continue;
			}
			job.along += std::max(0, moved);
			while (job.along >= Square && !job.path.isEmpty())
			{
				const Hop by = job.path.takeFirst();
				job.along -= Square;
				place(a->now, a->now.x + by.dx * Square, a->now.y + by.dy * Square, by.z >= 0 ? by.z : a->now.z);
				if (!job.path.isEmpty())
					job.motion.dir = dirTo(job.path.first().dx, job.path.first().dy);
			}
			return true;
		}
		const int d = a->dir;
		place(a->now, s.x, s.y, s.z);
		stand(*a, d);
		return false;
	}
	case SceneStep::Turn:
		return turned(*a, job);
	case SceneStep::Animate:
		while (job.left > 0)
		{
			if (job.motion.set < 0)
			{
				job.motion.set = s.a;
				job.motion.dir = a->dir;
			}
			if (animate(*a, job.motion, &moved, &rise))
			{
				place(a->now, a->now.x + stepX[a->dir] * moved, a->now.y + stepY[a->dir] * moved, a->now.z + rise);
				return true;
			}
			job.motion = Motion();
			job.left--;
		}
		return false;
	case SceneStep::Say:
		if (--job.left > 0)
			return true;
		job.pages.removeFirst();
		job.left = job.still;
		return !job.pages.isEmpty();
	case SceneStep::Wait:
		return --job.left > 0;
	case SceneStep::CameraTo:
	case SceneStep::CameraOn:
		if (scroll(job))
			return true;
		if (s.kind == SceneStep::CameraOn)
			camOn_ = s.who;
		return false;
	case SceneStep::FadeOut:
		return ++faded_ < FadeTicks;
	case SceneStep::FadeIn:
		faded_ = std::max(0, faded_ - 1);
		return faded_ > 0;
	default:
		return false;
	}
}

bool ScenePlay::tick()
{
	if (over_ || !problem_.isEmpty())
		return false;
	ticks_++;
	auto waited = [this] { return std::any_of(jobs_.cbegin(), jobs_.cend(), [](const Job &j) { return j.waited; }); };
	QSet<int> busy;
	for (int i = 0; i < jobs_.size();)
	{
		// One thing at a time for each: what is asked of them meanwhile comes after it. They can talk while they walk.
		const SceneStep &s = jobs_[i].step;
		const bool acts = s.kind == SceneStep::Walk || s.kind == SceneStep::Turn || s.kind == SceneStep::Animate;
		if (acts && busy.contains(s.who))
		{
			i++;
			continue;
		}
		if (acts)
			busy.insert(s.who);
		if (run(jobs_[i]))
			i++;
		else
			jobs_.removeAt(i);
	}
	while (at_ < scene_.steps.size() && !waited())
	{
		// The step it is at is the last one set going, until it no longer waits.
		if (std::exchange(taken_, false))
		{
			at_++;
			continue;
		}
		const SceneStep s = scene_.steps[at_];
		// The end of the routine, not of a branch: those are ifs that leave when the scene should not play.
		if (s.kind == SceneStep::Code && s.depth == 0 && untilDepth_ < 0 && s.text.trimmed() == QLatin1String("return;"))
		{
			at_ = int(scene_.steps.size());
			break;
		}
		if (!passes(at_))
			take(s, at_);
		taken_ = true;
	}
	follow();
	if (at_ >= scene_.steps.size() && jobs_.isEmpty())
		over_ = true;
	return !over_;
}

QVector<ScenePlay::Said> ScenePlay::said() const
{
	QVector<Said> out;
	for (const Job &j : jobs_)
		if (j.step.kind == SceneStep::Say && !j.pages.isEmpty())
			out << Said{j.step.who, j.pages.first()};
	return out;
}

QString ScenePlay::skippedText() const
{
	// "2-4, 7 (usecode, which only the game runs)", by why.
	QStringList reasons, out;
	for (const QString &why : skipped_)
		if (!reasons.contains(why))
			reasons << why;
	for (const QString &why : reasons)
	{
		QStringList runs;
		int first = -1, last = -1;
		auto end = [&] {
			if (first >= 0)
				runs << (first == last ? QString::number(first + 1) : QStringLiteral("%1-%2").arg(first + 1).arg(last + 1));
		};
		for (auto s = skipped_.cbegin(); s != skipped_.cend(); ++s)
		{
			if (s.value() != why)
				continue;
			if (s.key() != last + 1 || first < 0)
			{
				end();
				first = s.key();
			}
			last = s.key();
		}
		end();
		out << QObject::tr("%1 (%2)").arg(runs.join(QStringLiteral(", ")), why);
	}
	return out.join(QStringLiteral("; "));
}
