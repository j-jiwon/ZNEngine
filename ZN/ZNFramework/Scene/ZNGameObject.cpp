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

ZNMatrix4 ZNGameObject::GetLocalMatrix() const
{
	const auto same = [](const ZNVector3& a, const ZNVector3& b) { return a.x == b.x && a.y == b.y && a.z == b.z; };
	if (!hasLocal || !same(localOf.position, transform.position) || !same(localOf.rotation, transform.rotation) || !same(localOf.scale, transform.scale))
	{
		localOf = transform;
		local = transform.GetWorldMatrix();
		hasLocal = true;
	}
	return local;
}

ZNMatrix4 ZNGameObject::GetWorldMatrix() const
{
	// Row-vector convention (v * S*R*T), matching Transform::GetWorldMatrix():
	// apply this node's local transform first, then the parent's world transform.
	return parent ? (GetLocalMatrix() * parent->GetWorldMatrix()) : GetLocalMatrix();
}
