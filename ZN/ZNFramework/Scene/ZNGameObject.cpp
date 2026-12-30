#include "ZNGameObject.h"
#include <algorithm>
#include "ZNFramework/Math/ZNMatrix4.h"

using namespace ZNFramework;

int ZNGameObject::sDrawCalls = 0;
int ZNGameObject::sLastFrameDrawCalls = 0;
int ZNGameObject::sTriangles = 0;
int ZNGameObject::sLastFrameTriangles = 0;
int ZNGameObject::sVertices = 0;
int ZNGameObject::sLastFrameVertices = 0;

void ZNGameObject::AddChild(ZNGameObject* child)
{
	if (!child || child == this || child->parent == this)
		return;
	child->DetachFromParent();
	child->parent = this;
	children.push_back(child);
}

void ZNGameObject::DetachFromParent()
{
	if (!parent)
		return;
	auto& siblings = parent->children;
	siblings.erase(std::remove(siblings.begin(), siblings.end(), this), siblings.end());
	parent = nullptr;
}

void ZNGameObject::UpdateLocal() const
{
	static uint64 last = 0;
	const auto same = [](const ZNVector3& a, const ZNVector3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
	if (!localVersion || !same(localOf.position, transform.position) || !same(localOf.rotation, transform.rotation) || !same(localOf.scale, transform.scale))
	{
		localOf = transform;
		local = transform.GetWorldMatrix();
		localVersion = ++last;
	}
}

ZNMatrix4 ZNGameObject::GetLocalMatrix() const
{
	UpdateLocal();
	return local;
}

uint64 ZNGameObject::GetPlaceVersion() const
{
	UpdateLocal();
	return parent ? localVersion * 0x9e3779b97f4a7c15ull + parent->GetPlaceVersion() : localVersion;
}

ZNMatrix4 ZNGameObject::GetWorldMatrix() const
{
	// Row-vector convention (v * S*R*T), matching Transform::GetWorldMatrix():
	// apply this node's local transform first, then the parent's world transform.
	return parent ? (GetLocalMatrix() * parent->GetWorldMatrix()) : GetLocalMatrix();
}
