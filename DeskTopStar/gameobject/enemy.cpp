#include	<cstdint>
#include	"enemy.h"
#include	"player.h"
#include	"wall.h"
#include	"field.h"
#include	"../system/collision.h"
#include	"../system/commontypes.h"
#include	"../system/transform.h"
#include	"../system/meshmanager.h"
#include    "../system/CGmdlMeshRenderer.h"

namespace {

	// 角度を -PI 〜 +PI の範囲に正規化する
	inline float NormalizeAngle(float radian)
	{
		while (radian > PI) { radian -= PI * 2.0f; }
		while (radian < -PI) { radian += PI * 2.0f; }
		return radian;
	}

	// current から dest へ、差分の rate 割合だけ近づけた角度を返す(最短回り)
	inline float ApproachAngle(float current, float dest, float rate)
	{
		const float diff = NormalizeAngle(dest - current);
		return NormalizeAngle(current + diff * rate);
	}

	// from から to を見る Y軸角度を返す
	// 規約: rot.y = θ のとき前方向は (-sinθ, 0, -cosθ)
	inline float LookAtAngleY(const Vector3& from, const Vector3& to)
	{
		return std::atan2f(from.x - to.x, from.z - to.z);
	}

	// rot.y から前方向ベクトルを求める
	inline Vector3 ForwardFromAngleY(float radian)
	{
		return Vector3(-std::sinf(radian), 0.0f, -std::cosf(radian));
	}

	// XZ平面上の距離の2乗(平方根を避けるため2乗のまま比較に使う)
	inline float DistanceSqXZ(const Vector3& a, const Vector3& b)
	{
		const float dx = a.x - b.x;
		const float dz = a.z - b.z;
		return dx * dx + dz * dz;
	}

} // namespace mathutil

namespace {
	// 追跡対象とほぼ重なっている時は向きが暴れるため、この距離の2乗以下なら更新しない
	constexpr float DISTANCE_EPSILON_SQ = 0.0001f;
}

void enemy::init() 
{
	m_srt.pos = Vector3(0, 0, 0);

	m_srt.scale = Vector3(0.1f, 0.1f, 0.1f);

	m_srt.rot = Vector3(0, 0, 0);
}

void enemy::update(uint64_t dt) 
{
	updateTargetAngle();
	updateRotation();
	updateMove();
}

void enemy::draw(uint64_t dt) 
{

	Matrix4x4 mtx = m_srt.GetMatrix();	

	auto* shader = ShaderManager::Get<CShader>("Shader3D_PBR");
	auto* renderer = MeshManager::GetRenderer<CGmdlMeshRenderer>(m_meshid);

	if (shader && renderer) {
		shader->SetGPU();
		Renderer::SetWorldMatrix(&mtx);
		renderer->DrawPbr();
	}
}

void enemy::dispose()
{

}

// 追跡対象の方向を目標角度にセットする
void enemy::updateTargetAngle() {

	player* p = m_ownerscene->GetGameObject<player>();
	if (p == nullptr) { return; }	// プレイヤー不在なら現在の目標角度を維持

	const Vector3 ppos = p->getSRT().pos;

	if (DistanceSqXZ(m_srt.pos, ppos) < DISTANCE_EPSILON_SQ) { return; }

	m_destrot.y = LookAtAngleY(m_srt.pos, ppos);
}

// 目標角度へなめらかに向き直る
void enemy::updateRotation() {

	m_srt.rot.y = ApproachAngle(m_srt.rot.y, m_destrot.y, RATE_ROTATE_MODEL);
}

// 正面方向へ加速し、慣性をかけて位置を更新する
void enemy::updateMove() {

	// 壁との当たり判定
	std::vector<wall*> wallobjs = m_ownerscene->GetGameObjects<wall>();

	// 移動前の座標（壁のどちら側にいたかの基準になる）
	const Vector3 basepos = m_srt.pos;

	// プレイヤの当たり判定用の球
	GM31::GE::Collision::BoundingSphere bs;
	bs.radius = COLLISION_RADIUS;
	bs.center = basepos + m_move;

	m_ishitwall = false;

	// 1つの壁から押し出された結果、別の壁にめり込むことがあるので
	// めり込みが無くなるまで（最大 MAX_WALL_RESOLVE 回）繰り返す
	bool ishitthisloop = false;

	for (int loopcnt = 0; loopcnt < MAX_WALL_RESOLVE; loopcnt++) {

		ishitthisloop = false;

		// 今の移動量での次フレーム位置
		Vector3 nextpos = basepos + m_move;

		for (const auto& wallobj : wallobjs) {
			CPlane pl = wallobj->getEquation();
			PLANEINFO plinfo = pl.GetPlaneInfo();

			// 壁（無限平面）までの符号付き距離で大まかに絞り込む
			float lng = GM31::GE::Collision::calcPlaneDistance(plinfo.plane, nextpos);
			if (fabsf(lng) >= bs.radius) {
				continue;		// 平面から十分離れている
			}

			// 壁の板（OBB）と球で判定する
			GM31::GE::Collision::BoundingBoxOBB obb;

			SRT wallsrt = wallobj->getSRT();

			obb.lengthx = wallobj->getwidth();
			obb.lengthy = wallobj->getheight();
			obb.lengthz = wallobj->getthick();

			obb.worldcenter = wallsrt.pos;
			wallsrt.scale = Vector3(1, 1, 1);
			Matrix4x4 mtx = wallsrt.GetMatrix();
			obb.axisX = mtx.Right();
			obb.axisY = mtx.Up();
			obb.axisZ = mtx.Forward();

			bs.center = nextpos;

			if (GM31::GE::Collision::CollisionSphereOBB(bs, obb) == false) {
				continue;		// 板の範囲外を通過している
			}

			// めり込みベクトルを求める
			Vector3 penetration = GM31::GE::Collision::calcPenetrationVector(
				plinfo.plane, basepos, nextpos, bs.radius);

			// ちょうど接しているだけなら押し出す必要は無い
			if (penetration.LengthSquared() <= WALL_EPSILON) {
				continue;
			}

			// 壁との交点を求める（デバッグ表示用）
			GM31::GE::Collision::calcWallCrossPoint(
				plinfo.plane, basepos, m_move, m_crosspoint);

			m_penetration = penetration;

			// 次フレーム位置をめり込みベクトル分だけ押し出す
			nextpos += penetration;

			// 押し出された新しい位置から、移動量(m_move)を逆算する
			// （これにより、自然に壁に沿った移動ベクトルになります）
			m_move = nextpos - basepos;

			ishitthisloop = true;

			m_ishitwall = true;
		}

		// どの壁ともめり込まなくなったら終了
		if (ishitthisloop == false) {
			break;
		}
	}

	m_move += ForwardFromAngleY(m_srt.rot.y) * VALUE_MOVE_MODEL;

	/// 位置移動
	m_srt.pos += m_move;

	// 地面との当たり判定（移動後の位置で高さを求める）
	field* fieldobj = m_ownerscene->GetGameObject<field>();

	float height = fieldobj->GetHeight2(m_srt.pos);
	m_srt.pos.y = height;

	// 移動量に慣性をかける(減速率)
	m_move += -m_move * RATE_MOVE_MODEL;
}
