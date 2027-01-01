import math

import numpy as np

from figure import soft, unit

CARRY = ((-0.13, -0.24, 1.16), (0.64, -0.62, 0.36))
AIMED = ((-0.055, -0.33, 1.515), (0.0, -1.0, 0.0))
FOREGRIP = 0.20


def quaternion(m):
    w = math.sqrt(max(0, 1 + m[0, 0] + m[1, 1] + m[2, 2])) / 2
    x = math.copysign(math.sqrt(max(0, 1 + m[0, 0] - m[1, 1] - m[2, 2])) / 2, m[2, 1] - m[1, 2])
    y = math.copysign(math.sqrt(max(0, 1 - m[0, 0] + m[1, 1] - m[2, 2])) / 2, m[0, 2] - m[2, 0])
    z = math.copysign(math.sqrt(max(0, 1 - m[0, 0] - m[1, 1] + m[2, 2])) / 2, m[1, 0] - m[0, 1])
    return unit(np.array([w, x, y, z]))


def matrix(q):
    w, x, y, z = q
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)], [2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)],
                     [2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)]])


def between(a, b, t):
    p, q = quaternion(a), quaternion(b)
    return matrix(unit(p * (1 - t) + (q if p @ q >= 0 else -q) * t))


def mixed(a, b, t):
    out = np.array(a)
    for i in range(len(a)):
        out[i, :3, :3] = between(a[i, :3, :3], b[i, :3, :3], t)
        out[i, :3, 3] = a[i, :3, 3] * (1 - t) + b[i, :3, 3] * t
    return out


def frame(along, normal):
    a = unit(along)
    n = unit(np.asarray(normal) - a * (a @ np.asarray(normal)))
    return np.stack([a, np.cross(n, a), n], 1)


def whole(turn, at, pivot):
    m = np.eye(4)
    m[:3, :3] = turn
    m[:3, 3] = np.asarray(at) - turn @ np.asarray(pivot)
    return m


def gun_frame(at, way):
    f = unit(way)
    left = unit(np.cross((0, 0, 1), f))
    m = np.eye(4)
    m[:3, :3] = np.stack([left, -f, np.cross(f, left)], 1)
    m[:3, 3] = at
    return m


def shorter(body, clip, shares):
    clip = np.array(clip)
    for end in "LR":
        chain = [body.at(n + end) for n in ("thigh.", "shin.", "foot.", "toe.")]
        parents = [body.at("hips")] + chain[:-1]
        local = [np.linalg.inv(clip[:, p]) @ clip[:, i] for p, i in zip(parents, chain)]
        for p, i, own, share in zip(parents, chain, local, shares):
            q = np.array([quaternion(m[:3, :3]) for m in own])
            q[q @ q[0] < 0] *= -1
            straight = np.linalg.inv(body.rest[p]) @ body.rest[i]
            middle = between(straight[:3, :3], matrix(unit(q.mean(0))), 0.60 if i != chain[2] else 1.0)
            for k in range(len(clip)):
                own[k, :3, :3] = between(middle, own[k, :3, :3], share)
                clip[k, i] = clip[k, p] @ own[k]
    return clip


def turned(axis, angle):
    x, y, z = axis
    k = np.array([[0, -z, y], [z, 0, -x], [-y, x, 0]])
    return np.eye(3) + math.sin(angle) * k + (1 - math.cos(angle)) * k @ k


def swung(body, pose, names, pivot, turn):
    move = whole(turn, pivot, pivot)
    for i, n in enumerate(body.bones):
        if any(k in n for k in names):
            pose[i] = move @ pose[i]


def upright(body, clip, share=0.45, gaze=0.6):
    clip, upper = np.array(clip), ("spine", "neck", "head", "shoulder", "arm", "hand", "f_", "thumb")
    hips, neck, head = body.at("spine.001"), body.at("neck"), body.at("head")
    lean = [math.atan2(-(p[neck][1, 3] - p[hips][1, 3]), p[neck][2, 3] - p[hips][2, 3]) for p in clip]
    for p in clip:
        swung(body, p, upper, p[hips][:3, 3].copy(), turned((1, 0, 0), -share * float(np.mean(lean))))
        up = p[head][:3, :3] @ body.rest[head][:3, :3].T
        down = math.asin(float(np.clip((up @ np.array([0, -1, 0]))[2], -1, 1)))
        swung(body, p, ("neck",), p[neck][:3, 3].copy(), np.eye(3))
        swung(body, p, ("head",), p[head][:3, 3].copy(), turned((1, 0, 0), gaze * down))
    return clip


def relaxed(body, pose, tuck=0.20):
    pose = np.array(pose)
    for end, side in (("R", -1), ("L", 1)):
        at = body.at("upper_arm." + end)
        mine = [n[4:] for n in body.bones if n.endswith("." + end) and any(k in n for k in ("arm", "hand", "f_", "thumb"))]
        move = whole(turned((0, 1, 0), side * tuck), pose[at][:3, 3].copy(), pose[at][:3, 3].copy())
        for n in mine:
            pose[body.at(n)] = move @ pose[body.at(n)]
    return pose


def hold(body, pose, gun, flare):
    pose = np.array(pose)
    forward, left, up = -gun[:3, 1], gun[:3, 0], gun[:3, 2]
    grip = gun[:3, 3]
    for end, side in (("R", -1), ("L", 1)):
        arm, fore, hand = (body.at(n + end) for n in ("upper_arm.", "forearm.", "hand."))
        rest = [body.rest[i][:3, 3] for i in (arm, fore, hand)]
        if side < 0:
            way, palm = unit(forward - 0.25 * up), left
            wrist = grip - way * 0.075 - palm * 0.030 - up * 0.01
        else:
            way, palm = unit(forward * 0.75 - left * 0.55 + up * 0.25), unit(up - 0.25 * left)
            wrist = grip + forward * FOREGRIP - way * 0.085 + palm * 0.004
        shoulder = pose[arm][:3, 3]
        one, two = np.linalg.norm(rest[1] - rest[0]), np.linalg.norm(rest[2] - rest[1])
        gap = wrist - shoulder
        far = min(np.linalg.norm(gap), (one + two) * 0.998)
        d = unit(gap)
        wrist = shoulder + d * far
        along = (one * one - two * two + far * far) / (2 * far)
        out = np.array([side * 0.75, 0.35, -0.9])
        if side > 0:
            out += flare * (np.array([1.0, 0.10, -0.60]) - out)
        out = unit(out - d * (d @ out))
        elbow = shoulder + d * along + out * math.sqrt(max(0, one * one - along * along))
        flex = np.cross(elbow - shoulder, wrist - elbow)
        base = (0, 0, -side)
        moves = {arm: whole(frame(elbow - shoulder, flex) @ frame(rest[1] - rest[0], base).T, shoulder, rest[0]),
                 fore: whole(frame(wrist - elbow, flex) @ frame(rest[2] - rest[1], base).T, elbow, rest[1]),
                 hand: whole(frame(way, palm) @ frame((side, 0, 0), (0, 0, -1)).T, wrist, rest[2])}
        held = body.clips["aim"][0]
        for i, m in moves.items():
            pose[i] = m @ body.rest[i]
        for i, name in enumerate(body.bones):
            if name.endswith("." + end) and ("f_" in name or "thumb" in name):
                pose[i] = pose[hand] @ np.linalg.inv(held[hand]) @ held[i]
    return pose


def chest(body, pose):
    i = body.at("spine.003")
    return pose[i] @ np.linalg.inv(body.rest[i])


def carrying(body, pose):
    c = chest(body, pose)
    centre = np.array([0, 0, 1.25])
    move = np.eye(4)
    move[:3, :3] = between(np.eye(3), c[:3, :3], 0.75)
    move[:3, 3] = (c @ np.append(centre, 1))[:3] - move[:3, :3] @ centre
    return move @ gun_frame(*CARRY)


def trooper_run(body):
    out = []
    for pose in body.clips["run"]:
        gun = carrying(body, pose)
        out.append((hold(body, pose, gun, 1.0), gun, 0.0))
    return out


def trooper_shot(body, frames=30):
    stand, start, out = body.clips["aim"][0], body.clips["run"][0], []
    for i in range(frames):
        t = 10 * i / frames
        share = float(soft(t, 0.0, 2.8) * (1 - soft(t, 6.6, 10.0)))
        kick = float(soft(t, 3.9, 4.15) * (1 - soft(t, 4.3, 5.8)))
        pose = mixed(start, stand, share)
        back = np.eye(4)
        back[:3, 3] = (0, 0.03 * kick, 0.0)
        for k in range(1, len(pose)):
            if not any(n in body.bones[k] for n in ("thigh", "shin", "foot", "toe", "hips")):
                pose[k] = back @ pose[k]
        raised = float(soft(share, 0.25, 0.95))
        up = back @ gun_frame((AIMED[0][0], AIMED[0][1], AIMED[0][2]), (0.0, -1.0, 0.10 * kick))
        gun = mixed(carrying(body, pose)[None], up[None], raised)[0]
        out.append((hold(body, pose, gun, 1 - raised), gun, float(4.0 <= t < 4.7)))
    return out


def skinned(corners, weights, moves):
    full = np.concatenate([corners, np.ones((len(corners), 1))], 1)
    return np.einsum("vb,bij,vj->vi", weights, moves, full)[:, :3]
