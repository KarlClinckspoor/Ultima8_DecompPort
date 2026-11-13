// MOTCHECK: the port's game/u8/motcheck.cpp (included, compiled as it is).
//
// The tracker: the port's MotionTracker holds a host pointer (collisions) where the DOS one
// has a far pointer, so the layouts part from offset 29h. The fuzzer passes the DOS bytes
// (32h); the glue builds the port's object field by field from them (the table below: DOS
// offset, port offset by offsetof, size) and writes the fields back after the call, so the
// DOS-layout bytes are what is compared. collisions is not converted: the port object gets
// a null pointer and the DOS bytes at 29h..2Ch are left as they were (check() neither reads
// nor writes the field on either side; a DOS write there would show as a difference).
// MotionTrackerInternalFlags has no pointers and the same packed layout (motcheck.cpp checks
// the offsets), so its 15h bytes are the object.
//
// The callees are stubs (stubs.py): CollisionBuffer::surfaceFlags and volumeFlags (colbuf.cpp,
// not linked), and MotionTracker::collision (motrak.cpp, not linked).
#include <stddef.h>
#include <string.h>

#include "motcheck.cpp"

#include "fuzzhost.h"
#include "fzstubs.h"
#include "glue_world.h"

static_assert(sizeof(MotionTrackerInternalFlags) == 0x15, "MotionTrackerInternalFlags keeps its DOS layout");

int16_t CollisionBuffer::surfaceFlags(TypeFlag &type)
{
	FzArg a[] = {fz_ptr(&type)};
	return (int16_t)fz_stub_call("CollisionBuffer::surfaceFlags", 1, a);
}

int16_t CollisionBuffer::volumeFlags(TypeFlag &type)
{
	FzArg a[] = {fz_ptr(&type)};
	return (int16_t)fz_stub_call("CollisionBuffer::volumeFlags", 1, a);
}

// The tracker object the glue built, and the fuzzer's DOS-layout bytes it stands for: a call
// on the object is logged as a call on those bytes (the DOS side's pointer meaning).
static void *fz_tracker_obj, *fz_tracker_dos;

void MotionTracker::collision(uint16_t item, int16_t dx, int16_t dy, int16_t dz, uint8_t hit)
{
	FzArg a[] = {fz_ptr(this == fz_tracker_obj ? fz_tracker_dos : (void *)this), fz_val(item), fz_val((uint16_t)dx), fz_val((uint16_t)dy), fz_val((uint16_t)dz),
	             fz_val(hit)};
	fz_stub_call("MotionTracker::collision", 6, a);
}

#define DOS_TRACKER 0x32
#define F(member, dos) {dos, offsetof(MotionTracker, member), sizeof(((MotionTracker *)0)->member)}
static const struct { size_t dos, port, size; } tracker_fields[] = {
	F(volumeMask, 0x00), F(surfaceMask, 0x02), F(xd, 0x04), F(yd, 0x06), F(zd, 0x08), F(pad_0a, 0x0a),
	F(hitDx, 0x10), F(hitDy, 0x12), F(hitDz, 0x14), F(dx, 0x16), F(dy, 0x18), F(dz, 0x1a), F(floorGap, 0x1c),
	F(point, 0x1e), F(blocked, 0x23), F(item, 0x25), F(hitItem, 0x27),
	// collisions: DOS 29h, a far pointer (4 bytes); not converted (see above)
	F(target, 0x2d), F(targetFirst, 0x2f), F(targetHit, 0x30), F(offMap, 0x31),
};
#undef F

FZ_EXPORT void fz_MotionCheck(uint8_t *tracker, uint16_t item, uint8_t *mflags, uint16_t *x, uint16_t *y, uint8_t *z,
                              uint16_t *type, uint16_t *status, uint8_t *typeflags)
{
	fz_set_items(x, y, z, type, status, 0);
	GlobalTypes.typeFlags = (TypeFlag *)typeflags;
	alignas(MotionTracker) unsigned char storage[sizeof(MotionTracker)];
	memset(storage, 0, sizeof(storage));
	for (auto &f : tracker_fields)
		memcpy(storage + f.port, tracker + f.dos, f.size);
	MotionTracker *mt = (MotionTracker *)storage;
	fz_tracker_obj = mt;
	fz_tracker_dos = tracker;
	mt->check(item, *(MotionTrackerInternalFlags *)mflags);
	for (auto &f : tracker_fields)
		memcpy(tracker + f.dos, storage + f.port, f.size);
}
