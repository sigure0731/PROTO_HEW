#include "PhysicsSystem.h"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "CollisionDispatch.h"
#include "GameObject.h"

namespace
{
	using Clock = std::chrono::steady_clock;

	// returns ms since `mark`, then moves `mark` to now so phases can be chained
	float Lap(Clock::time_point& mark)
	{
		const Clock::time_point now = Clock::now();
		const float ms = std::chrono::duration<float, std::milli>(now - mark).count();
		mark = now;
		return ms;
	}
}

void PhysicsSystem::Register(Rigidbody2DComponent* rigidbody, Collider2D* collider, GameObject* gameObject)
{
	rigidbody->SetInertia(collider->ComputeInertia(rigidbody->GetMass()));
	entries.emplace_back(rigidbody, collider, gameObject);

	// 同じオブジェクトがもう入っていたら、前のほうを指したままにする（RebuildEntryIndex と同じ）
	entryIndex.try_emplace(gameObject, entries.size() - 1);

	// entries が作り直されると、動かないものの格子が持つ Entry* も無効になる
	isStaticGridValid = false;
}

void PhysicsSystem::AttachRBToEntry(GameObject* object, Rigidbody2DComponent* rb)
{
	Entry& entry = GetOrCreate(object);
	entry.rigidbody = rb;

	if (entry.collider)
	{
		rb->SetInertia(entry.collider->ComputeInertia(rb->GetMass()));
	}
}

void PhysicsSystem::AttachColliderToEntry(GameObject* object, Collider2D* col)
{
	Entry& entry = GetOrCreate(object);
	entry.collider = col;

	if (entry.rigidbody)
	{
		entry.rigidbody->SetInertia(col->ComputeInertia(entry.rigidbody->GetMass()));
	}
}

void PhysicsSystem::Unregister(GameObject* gameObject)
{
	// 消えることを、接触していた相手へ知らせる。
	//
	// 知らせずに消すと、相手は破棄済みのポインタを持ち続ける。
	// PlayerController の groundContacts がまさにこれで、
	// 壊れる壁を壊したあとにそのポインタを使って
	// アクセス違反になる。
	// Scene は Unregister を済ませてから実体を消すので、
	// この時点ではまだ安全に触れられる
	for (const ColliderPair& pair : previousOverlaps)
	{
		if (pair.a == gameObject && pair.b != nullptr)
		{
			pair.b->NotifyColliderLeave2D(*gameObject);
		}
		else if (pair.b == gameObject && pair.a != nullptr)
		{
			pair.a->NotifyColliderLeave2D(*gameObject);
		}
	}

	std::erase_if(entries, [gameObject](const Entry& entry)
		{
			return entry.gameObject == gameObject;
		});
	RebuildEntryIndex();

	const auto matchesPair = [gameObject](const ColliderPair& pair)
		{
			return pair.a == gameObject || pair.b == gameObject;
		};

	std::erase_if(previousOverlaps, matchesPair);
	std::erase_if(currentOverlaps, matchesPair);

	// entries reallocated, so every Entry* the grid holds is now dangling
	grid.clear();
	isStaticGridValid = false;
	contacts.clear();
}

// entries を詰め直したあと、オブジェクト → 何番目 の表を作り直す。
// 同じオブジェクトが 2 回入っていたら、前のほうを残す
// （以前の GetOrCreate は前から探していたので、前のほうを返していた）
void PhysicsSystem::RebuildEntryIndex()
{
	entryIndex.clear();
	entryIndex.reserve(entries.size());

	for (size_t i = 0; i < entries.size(); ++i)
	{
		entryIndex.try_emplace(entries[i].gameObject, i);
	}
}

void PhysicsSystem::UnregisterMany(const std::unordered_set<GameObject*>& removed)
{
	if (removed.empty())
	{
		return;
	}

	// 消えることを、接触していた相手へ知らせる（Unregister と同じ理由）。
	// 相手も一緒に消えるなら知らせなくてよい
	for (const ColliderPair& pair : previousOverlaps)
	{
		const bool isARemoved = removed.contains(pair.a);
		const bool isBRemoved = removed.contains(pair.b);

		if (isARemoved && !isBRemoved && pair.b != nullptr)
		{
			pair.b->NotifyColliderLeave2D(*pair.a);
		}
		else if (isBRemoved && !isARemoved && pair.a != nullptr)
		{
			pair.a->NotifyColliderLeave2D(*pair.b);
		}
	}

	std::erase_if(entries, [&removed](const Entry& entry)
		{
			return removed.contains(entry.gameObject);
		});
	RebuildEntryIndex();

	const auto matchesPair = [&removed](const ColliderPair& pair)
		{
			return removed.contains(pair.a) || removed.contains(pair.b);
		};

	std::erase_if(previousOverlaps, matchesPair);
	std::erase_if(currentOverlaps, matchesPair);

	// entries が詰め直されたので、Entry* を持っているものは全部無効
	grid.clear();
	contacts.clear();
	isStaticGridValid = false;
}

void PhysicsSystem::Update(const float deltaTime)
{
	lastDeltaTime = deltaTime;

	stepsSinceRead += 1;

	const Clock::time_point start = Clock::now();
	Clock::time_point mark = start;

	// 1. integrate
	IntegrateForces(deltaTime);
	debugStats.integrateMs = Lap(mark);

	// 2. broad phase
	RebuildGrid();
	const std::vector<EntryPair> candidatePairs = GenerateCandidatePairs();
	debugStats.broadPhaseMs = Lap(mark);

	// 3. narrow phase -> builds constraints and fires overlap events
	currentOverlaps.clear();
	contacts.clear();
	ProcessPairs(candidatePairs);
	debugStats.narrowPhaseMs = Lap(mark);

	// 4. relax the whole contact set repeatedly.
	for (int iteration = 0; iteration < velocityIterations; iteration++)
	{
		for (ContactConstraint& constraint : contacts)
		{
			SolveVelocityConstraint(constraint);
		}
	}
	debugStats.solveMs = Lap(mark);

	// 5. push bodies out of penetration once, after velocities have settled
	for (const ContactConstraint& constraint : contacts)
	{
		CorrectPositions(constraint);
	}
	debugStats.positionMs = Lap(mark);

	// 6. sleep is evaluated AFTER resolution.
	for (Entry& entry : entries)
	{
		if (entry.rigidbody)
		{
			entry.rigidbody->UpdateSleep(deltaTime);
		}
	}

	// 7. exit events
	for (const ColliderPair& pair : previousOverlaps)
	{
		if (!currentOverlaps.contains(pair))
		{
			pair.a->NotifyColliderLeave2D(*pair.b);
			pair.b->NotifyColliderLeave2D(*pair.a);
		}
	}

	previousOverlaps = currentOverlaps;

	for (Entry& entry : entries)
	{
		if (entry.rigidbody)
		{
			entry.rigidbody->ClearAccumulator();
		}
	}
	debugStats.sleepAndEventsMs = Lap(mark);

	debugStats.totalMs = std::chrono::duration<float, std::milli>(Clock::now() - start).count();

	debugStats.bodies = static_cast<int>(entries.size());
	debugStats.gridCells = static_cast<int>(grid.size());
	debugStats.candidatePairs = static_cast<int>(candidatePairs.size());
	debugStats.contacts = static_cast<int>(contacts.size());
	debugStats.overlaps = static_cast<int>(currentOverlaps.size());
}

void PhysicsSystem::IntegrateForces(const float deltaTime)
{
	for (Entry& entry : entries)
	{
		if (!entry.rigidbody)
		{
			continue;
		}

		entry.rigidbody->Integrate(deltaTime);
	}
}

void PhysicsSystem::AddToGrid(
	std::unordered_map<CellCoord, std::vector<Entry*>, CellCoordHash>& target,
	Entry& entry)
{
	const AABB box = entry.collider->GetWorldAABB();

	const CellCoord minCell = GetCellCoord(box.min);
	const CellCoord maxCell = GetCellCoord(box.max);

	for (int cx = minCell.x; cx <= maxCell.x; cx++)
	{
		for (int cy = minCell.y; cy <= maxCell.y; cy++)
		{
			target[CellCoord{ cx, cy }].push_back(&entry);
		}
	}
}

PhysicsSystem::StaticKey PhysicsSystem::MakeStaticKey(Entry& entry)
{
	StaticKey key;
	key.entry = &entry;

	if (!entry.collider || !entry.rigidbody)
	{
		return key;
	}

	const TransformComponent& transform = entry.rigidbody->GetTransformComp();
	key.position = transform.GetPosition();
	key.rotation = transform.GetRotation();
	key.scale = transform.GetScale();
	key.isActive = entry.collider->IsColliderActive();
	key.isStatic = entry.rigidbody->IsStatic();
	return key;
}

bool PhysicsSystem::IsSameStaticKey(const StaticKey& l, const StaticKey& r)
{
	const auto same = [](const DirectX::XMFLOAT3& a, const DirectX::XMFLOAT3& b)
		{
			return a.x == b.x && a.y == b.y && a.z == b.z;
		};

	return l.entry == r.entry &&
		l.isActive == r.isActive &&
		l.isStatic == r.isStatic &&
		same(l.position, r.position) &&
		same(l.rotation, r.rotation) &&
		same(l.scale, r.scale);
}

void PhysicsSystem::InsertStatic(StaticKey& key)
{
	Entry& entry = *key.entry;
	key.isInGrid = false;

	if (!entry.collider || !entry.rigidbody || !key.isActive || !key.isStatic)
	{
		return;
	}

	const AABB box = entry.collider->GetWorldAABB();
	key.minCell = GetCellCoord(box.min);
	key.maxCell = GetCellCoord(box.max);
	key.isInGrid = true;

	for (int cx = key.minCell.x; cx <= key.maxCell.x; cx++)
	{
		for (int cy = key.minCell.y; cy <= key.maxCell.y; cy++)
		{
			staticGrid[CellCoord{ cx, cy }].push_back(&entry);
		}
	}
}

void PhysicsSystem::RemoveStatic(StaticKey& key)
{
	if (!key.isInGrid)
	{
		return;
	}

	key.isInGrid = false;

	for (int cx = key.minCell.x; cx <= key.maxCell.x; cx++)
	{
		for (int cy = key.minCell.y; cy <= key.maxCell.y; cy++)
		{
			if (const auto it = staticGrid.find(CellCoord{ cx, cy }); it != staticGrid.end())
			{
				std::erase(it->second, key.entry);
			}
		}
	}
}

void PhysicsSystem::RefreshStaticGrid()
{
	// 並び（entries）そのものが変わったときだけ、全部作り直す
	bool isSameList = isStaticGridValid && staticKeys.size() == entries.size();

	for (size_t i = 0; isSameList && i < entries.size(); ++i)
	{
		if (staticKeys[i].entry != &entries[i])
		{
			isSameList = false;
		}
	}

	if (!isSameList)
	{
		isStaticGridValid = true;
		staticGrid.clear();
		staticKeys.clear();
		staticKeys.reserve(entries.size());

		for (Entry& entry : entries)
		{
			staticKeys.push_back(MakeStaticKey(entry));
			InsertStatic(staticKeys.back());
		}

		return;
	}

	// 並びが同じなら、状態（位置など）が変わったものだけ入れ直す。
	// 比べるのは数を読むだけなので、格子に入れ直すよりずっと安い。
	// static でないものも並びに入れておくのは、static に切り替わったものに気づくため
	for (size_t i = 0; i < entries.size(); ++i)
	{
		StaticKey current = MakeStaticKey(entries[i]);

		if (IsSameStaticKey(staticKeys[i], current))
		{
			continue;
		}

		RemoveStatic(staticKeys[i]);
		staticKeys[i] = current;
		InsertStatic(staticKeys[i]);
	}
}

void PhysicsSystem::RebuildGrid()
{
	RefreshStaticGrid();

	grid.clear();

	for (Entry& entry : entries)
	{
		if (!entry.collider || !entry.rigidbody)
		{
			continue;
		}

		if (!entry.collider->IsColliderActive() || entry.rigidbody->IsStatic())
		{
			continue;
		}

		AddToGrid(grid, entry);
	}
}

std::vector<PhysicsSystem::EntryPair> PhysicsSystem::GenerateCandidatePairs()
{
	std::unordered_set<EntryPair, EntryPairHash> dedup;

	debugStats.rawPairChecks = 0;
	debugStats.maxPerCell = 0;

	// 静止物体同士は衝突候補にしない（前と同じ）。
	// なので「動くもの同士」と「動くもの × 動かないもの」だけを見ればよい
	for (const auto& [cell, movingInCell] : grid)
	{
		debugStats.maxPerCell = std::max(debugStats.maxPerCell, static_cast<int>(movingInCell.size()));

		for (size_t i = 0; i < movingInCell.size(); i++)
		{
			Entry* a = movingInCell[i];

			for (size_t j = i + 1; j < movingInCell.size(); j++)
			{
				debugStats.rawPairChecks += 1;
				dedup.insert(MakeCanonicalEntryPair(a, movingInCell[j]));
			}

			if (const auto it = staticGrid.find(cell); it != staticGrid.end())
			{
				for (Entry* b : it->second)
				{
					debugStats.rawPairChecks += 1;
					dedup.insert(MakeCanonicalEntryPair(a, b));
				}
			}
		}
	}

	return std::vector<EntryPair>(dedup.begin(), dedup.end());
}

void PhysicsSystem::ProcessPairs(const std::vector<EntryPair>& candidates)
{
	for (const EntryPair& pair : candidates)
	{
		// if not close enough for SAT checks skip
		if (!pair.a->collider->GetWorldAABB().IsOverlap(pair.b->collider->GetWorldAABB()))
		{
			continue;
		}

		const std::optional<CollisionManifold> manifold = CollisionDispatch::GetInstance().Test(
			*pair.a->collider, *pair.b->collider);

		// if not touching
		if (!manifold)
		{
			continue;
		}


		// 片方向足場の判定
		const bool aIsPlayer =
			pair.a->gameObject->GetTag() == ObjectTag::PLAYER;

		const bool bIsPlayer =
			pair.b->gameObject->GetTag() == ObjectTag::PLAYER;

		const bool aIsOneWay =
			pair.a->gameObject->GetTag() == ObjectTag::ONE_WAY_PLATFORM;

		const bool bIsOneWay =
			pair.b->gameObject->GetTag() == ObjectTag::ONE_WAY_PLATFORM;

		if ((aIsPlayer && bIsOneWay) || (bIsPlayer && aIsOneWay))
		{
			// プレイヤー側のEntryを取得
			const Entry* player = aIsPlayer ? pair.a : pair.b;

			// プレイヤーから足場に向かう法線を取得
			DirectX::XMFLOAT2 playerToPlatformNormal =
				aIsPlayer
				? manifold->normal
				: DirectX::XMFLOAT2{
					-manifold->normal.x,
					-manifold->normal.y
			};

			// 下入力ですり抜けている最中の床は、どの向きからでも無視する
			{
				const Entry* droppingPlatform = aIsPlayer ? pair.b : pair.a;

				if (player->rigidbody != nullptr &&
					player->rigidbody->IsDroppingThrough(
						droppingPlatform->collider->GetWorldAABB().max.y))
				{
					continue;
				}
			}

			const float velocityY = player->rigidbody->GetVelocity().y;

			// 足場の下側・横側からの接触、または上昇中は無視
			if (playerToPlatformNormal.y > -0.5f || velocityY > 0.f)
			{
				continue;
			}

			// 足元が床の上面より下にあるなら、その床は無視する。
			//
			// これが無いと、すり抜け床を縦に並べたときに
			// 体が上の床と重なり、その床の上まで一気に持ち上げられて
			// 瞬間移動したように見える。
			// 落下して乗る瞬間は少しめり込むので、
			// 1 フレームぶんの落下量だけ余裕を持たせる
			const Entry* platform = aIsPlayer ? pair.b : pair.a;

			const AABB playerAABB = player->collider->GetWorldAABB();
			const AABB platformAABB = platform->collider->GetWorldAABB();

			const float landingSlop =
				oneWaySupportSlop +
				std::abs(velocityY) * lastDeltaTime;

			if (playerAABB.min.y < platformAABB.max.y - landingSlop)
			{
				continue;
			}
		}

		const ColliderPair colliderPair = MakeCanonicalColliderPair(pair.a->gameObject, pair.b->gameObject);
		currentOverlaps.insert(colliderPair);




		// event handling

		// B側に渡す法線を反転する
		CollisionManifold manifoldForB = *manifold;
		manifoldForB.normal.x = -manifoldForB.normal.x;
		manifoldForB.normal.y = -manifoldForB.normal.y;

		if (!previousOverlaps.contains(colliderPair))
		{
			// A側には元の法線を渡す
			pair.a->gameObject->NotifyColliderEnter2D(
				*pair.b->gameObject, *manifold);

			// B側には反転した法線を渡す
			pair.b->gameObject->NotifyColliderEnter2D(
				*pair.a->gameObject, manifoldForB);
		}
		else
		{
			// A側には元の法線を渡す
			pair.a->gameObject->NotifyColliderStay2D(
				*pair.b->gameObject, *manifold);

			// B側には反転した法線を渡す
			pair.b->gameObject->NotifyColliderStay2D(
				*pair.a->gameObject, manifoldForB);
		}

		// if either collider is trigger -> skips physics
		if (pair.a->collider->IsTrigger() || pair.b->collider->IsTrigger())
		{
			continue;
		}

		BuildConstraint(pair.a, pair.b, *manifold);
	}
}

void PhysicsSystem::BuildConstraint(Entry* entryA, Entry* entryB, const CollisionManifold& manifold)
{
	Rigidbody2DComponent* a = entryA->rigidbody;
	Rigidbody2DComponent* b = entryB->rigidbody;

	if (manifold.contactCount <= 0)
	{
		return;
	}

	const float invMassSum = a->GetInvMass() + b->GetInvMass();
	if (invMassSum <= 0.f)
	{
		return;
	}

	// wake handling: a sleeper touched by something that can actually move gets
	// woken here, before the solver runs, so the solver never has to care
	const bool aMovable = !a->IsStatic() && !a->IsSleeping();
	const bool bMovable = !b->IsStatic() && !b->IsSleeping();

	if (!aMovable && !bMovable)
	{
		return;
	}

	if (a->IsSleeping() && bMovable)
	{
		a->Wake();
	}

	if (b->IsSleeping() && aMovable)
	{
		b->Wake();
	}

	// manifold normal points A -> B, so a normal pointing "up" means B is
	// resting on A
	if (manifold.normal.y > supportNormalThreshold)
	{
		b->MarkSupported();
	}
	else if (manifold.normal.y < -supportNormalThreshold)
	{
		a->MarkSupported();
	}

	ContactConstraint constraint;
	constraint.a = a;
	constraint.b = b;
	constraint.manifold = manifold;
	// プレイヤーと地面の接触か確認する。
	// 壁もGROUNDタグで管理されているため、接触方向も確認する。
	const bool isPlayerGroundContact =
		(entryA->gameObject->GetTag() == ObjectTag::PLAYER &&
			entryB->gameObject->GetTag() == ObjectTag::GROUND) ||
		(entryA->gameObject->GetTag() == ObjectTag::GROUND &&
			entryB->gameObject->GetTag() == ObjectTag::PLAYER);

	// 接触法線のX成分が大きい場合、壁との接触と判定する。
	const bool isWallContact = std::abs(manifold.normal.x) > 0.5f;

	// 上下方向の接触は、横に十分重なっているときだけ有効にする。
	//
	// 壁を押していると、プレイヤーは壁へ 1px 未満だけめり込む。
	// その状態で足元がタイルの境目に来ると、
	// 「幅 1px の出っ張りの上に立っている」形になり、
	// 物理が落下速度を打ち消してその場に留めてしまう。
	// そんな細い引っかかりでは体を支えないことにする。
	if (isPlayerGroundContact && !isWallContact)
	{
		const AABB aabbA = entryA->collider->GetWorldAABB();
		const AABB aabbB = entryB->collider->GetWorldAABB();

		const float overlapX =
			std::min(aabbA.max.x, aabbB.max.x) -
			std::max(aabbA.min.x, aabbB.min.x);

		if (overlapX < playerSupportMinOverlap)
		{
			return;
		}
	}

	// 横に並んだタイルの継ぎ目で止まらないようにする。
	//
	// タイルは 1 枚ずつ別の当たり判定を持つため、床の上を歩くと
	// 隣のタイルと横に数 px だけ重なる瞬間がある。
	// SAT は重なりが最も小さい軸を法線に選ぶので、そのとき
	// 床タイルから横向きの法線が出て、横の速度を打ち消してしまう。
	// 相手の上面が足元とほぼ同じ高さなら、それは床なので無視する
	if (isPlayerGroundContact && isWallContact)
	{
		const Entry* playerEntry =
			entryA->gameObject->GetTag() == ObjectTag::PLAYER
			? entryA
			: entryB;

		const Entry* groundEntry = playerEntry == entryA ? entryB : entryA;

		const AABB playerAABB = playerEntry->collider->GetWorldAABB();
		const AABB groundAABB = groundEntry->collider->GetWorldAABB();

		if (playerAABB.min.y >= groundAABB.max.y - seamIgnoreHeight)
		{
			return;
		}
	}

	if (isPlayerGroundContact && isWallContact)
	{
		// 壁に向かって入力し続けても、摩擦で壁に張り付かないようにする。
		// これにより、ブーストしていない状態では重力によって落下できる。
		constraint.friction = 0.f;
	}
	else
	{
		// プレイヤーと壁以外の接触は、従来どおり摩擦を計算する。
		constraint.friction = std::sqrt(a->GetFriction() * b->GetFriction());
	}
	constraint.restitution = std::min(a->GetRestitution(), b->GetRestitution());

	const DirectX::XMFLOAT3 posA = a->GetTransformComp().GetPosition();
	const DirectX::XMFLOAT3 posB = b->GetTransformComp().GetPosition();

	const DirectX::XMFLOAT2 normal = manifold.normal;

	// tangent is derived from the NORMAL, not from relative velocity.
	const DirectX::XMFLOAT2 tangent = { -normal.y, normal.x };

	float deepestApproach = 0.f;

	for (int i = 0; i < manifold.contactCount; i++)
	{
		const DirectX::XMFLOAT2 point = manifold.contacts[i];

		constraint.rA[i] = { point.x - posA.x, point.y - posA.y };
		constraint.rB[i] = { point.x - posB.x, point.y - posB.y };

		// effective mass along the normal, including the angular term (r x n)^2 * invI
		const float rACrossN = constraint.rA[i].x * normal.y - constraint.rA[i].y * normal.x;
		const float rBCrossN = constraint.rB[i].x * normal.y - constraint.rB[i].y * normal.x;

		constraint.normalMass[i] = invMassSum
			+ rACrossN * rACrossN * a->GetInvInertia()
			+ rBCrossN * rBCrossN * b->GetInvInertia();

		const float rACrossT = constraint.rA[i].x * tangent.y - constraint.rA[i].y * tangent.x;
		const float rBCrossT = constraint.rB[i].x * tangent.y - constraint.rB[i].y * tangent.x;

		constraint.tangentMass[i] = invMassSum
			+ rACrossT * rACrossT * a->GetInvInertia()
			+ rBCrossT * rBCrossT * b->GetInvInertia();

		const DirectX::XMFLOAT2 velA = a->GetVelAtPoint(constraint.rA[i]);
		const DirectX::XMFLOAT2 velB = b->GetVelAtPoint(constraint.rB[i]);

		const float velAlongNormal = (velB.x - velA.x) * normal.x + (velB.y - velA.y) * normal.y;
		deepestApproach = std::min(deepestApproach, velAlongNormal);
	}

	// a body only "lands" if it arrives fast enough to be worth bouncing
	if (std::abs(deepestApproach) < restitutionSlop)
	{
		constraint.restitution = 0.f;
	}

	contacts.push_back(constraint);
}

void PhysicsSystem::SolveVelocityConstraint(ContactConstraint& constraint) const
{
	Rigidbody2DComponent* a = constraint.a;
	Rigidbody2DComponent* b = constraint.b;

	const DirectX::XMFLOAT2 normal = constraint.manifold.normal;
	const DirectX::XMFLOAT2 tangent = { -normal.y, normal.x };

	for (int i = 0; i < constraint.manifold.contactCount; i++)
	{
		// --- normal impulse ---
		if (constraint.normalMass[i] > 0.f)
		{
			const DirectX::XMFLOAT2 velA = a->GetVelAtPoint(constraint.rA[i]);
			const DirectX::XMFLOAT2 velB = b->GetVelAtPoint(constraint.rB[i]);

			const float velAlongNormal = (velB.x - velA.x) * normal.x + (velB.y - velA.y) * normal.y;

			float lambda = -(1.0f + constraint.restitution) * velAlongNormal / constraint.normalMass[i];

			const float oldImpulse = constraint.normalImpulse[i];
			constraint.normalImpulse[i] = std::max(oldImpulse + lambda, 0.f);
			lambda = constraint.normalImpulse[i] - oldImpulse;

			a->ApplyImpulse({ -normal.x * lambda, -normal.y * lambda }, constraint.rA[i]);
			b->ApplyImpulse({ normal.x * lambda, normal.y * lambda }, constraint.rB[i]);
		}

		// --- friction impulse ---
		if (constraint.tangentMass[i] > 0.f)
		{
			const DirectX::XMFLOAT2 velA = a->GetVelAtPoint(constraint.rA[i]);
			const DirectX::XMFLOAT2 velB = b->GetVelAtPoint(constraint.rB[i]);

			const float velAlongTangent = (velB.x - velA.x) * tangent.x + (velB.y - velA.y) * tangent.y;

			float lambda = -velAlongTangent / constraint.tangentMass[i];

			const float maxFriction = constraint.friction * constraint.normalImpulse[i];

			const float oldImpulse = constraint.tangentImpulse[i];
			constraint.tangentImpulse[i] = std::clamp(oldImpulse + lambda, -maxFriction, maxFriction);
			lambda = constraint.tangentImpulse[i] - oldImpulse;

			a->ApplyImpulse({ -tangent.x * lambda, -tangent.y * lambda }, constraint.rA[i]);
			b->ApplyImpulse({ tangent.x * lambda, tangent.y * lambda }, constraint.rB[i]);
		}
	}
}

void PhysicsSystem::CorrectPositions(const ContactConstraint& constraint) const
{
	Rigidbody2DComponent* a = constraint.a;
	Rigidbody2DComponent* b = constraint.b;

	const float invMassSum = a->GetInvMass() + b->GetInvMass();
	if (invMassSum <= 0.f)
	{
		return;
	}

	const float depth = std::max(constraint.manifold.penetration - positionSlop, 0.f);
	if (depth <= 0.f)
	{
		return;
	}

	const float correction = depth / invMassSum * positionPercent;
	const DirectX::XMFLOAT2 normal = constraint.manifold.normal;

	const DirectX::XMFLOAT3 posA = a->GetTransformComp().GetPosition();
	const DirectX::XMFLOAT3 posB = b->GetTransformComp().GetPosition();

	a->GetTransformComp().SetPosition({
		posA.x - normal.x * correction * a->GetInvMass(),
		posA.y - normal.y * correction * a->GetInvMass(),
		posA.z
		});

	b->GetTransformComp().SetPosition({
		posB.x + normal.x * correction * b->GetInvMass(),
		posB.y + normal.y * correction * b->GetInvMass(),
		posB.z
		});
}

PhysicsSystem::CellCoord PhysicsSystem::GetCellCoord(const DirectX::XMFLOAT2 worldPos) const
{
	return CellCoord{
		.x = static_cast<int>(std::floor(worldPos.x / cellSize)),
		.y = static_cast<int>(std::floor(worldPos.y / cellSize))
	};
}

PhysicsSystem::EntryPair PhysicsSystem::MakeCanonicalEntryPair(Entry* a, Entry* b)
{
	if (a < b)
	{
		return EntryPair{ .a = a, .b = b };
	}

	return EntryPair{ .a = b, .b = a };
}

PhysicsSystem::ColliderPair PhysicsSystem::MakeCanonicalColliderPair(GameObject* a, GameObject* b)
{
	if (a < b)
	{
		return ColliderPair{ .a = a, .b = b };
	}

	return ColliderPair{ .a = b, .b = a };
}

PhysicsSystem::Entry& PhysicsSystem::GetOrCreate(GameObject* object)
{
	// 並びを前から探すと、新しいオブジェクト（まだ無いもの）のたびに全部を見ることになり、
	// ステージを読むときに 2500 個 × 2500 個ぶんになって、モードの切り替えが重くなっていた。
	// オブジェクトから並びの何番目かを引ける表を持っておく
	if (const auto it = entryIndex.find(object); it != entryIndex.end())
	{
		return entries[it->second];
	}

	entries.push_back(Entry{ nullptr, nullptr, object });
	entryIndex[object] = entries.size() - 1;

	// push_back may have reallocated, invalidating every Entry* in the grid
	grid.clear();
	isStaticGridValid = false;

	return entries.back();
}