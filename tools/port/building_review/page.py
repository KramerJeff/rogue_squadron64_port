import base64
import html
import json
from pathlib import Path
from string import Template

HERE = Path(__file__).resolve().parent
ANSWERS = (("approve", "Approve"), ("change", "Change it"), ("keep", "Keep today’s"))
WHICH = (("today", "Today"), ("new", "New"))


def image(data, alt):
    kind = "png" if data[:4] == b"\x89PNG" else "jpeg"
    return f'<img loading="lazy" src="data:image/{kind};base64,{base64.b64encode(data).decode()}" alt="{html.escape(alt)}">'


def listed(items):
    return "<ul>" + "".join(f"<li>{html.escape(x)}</li>" for x in items) + "</ul>"


def pair(kind, name, title, picture, note=lambda which: ""):
    return '<div class="two">' + "".join(
        f"<figure>{image(picture(kind, name, which), f'{title}, {label.lower()}')}<figcaption>{label}{note(which)}</figcaption></figure>"
        for which, label in WHICH) + "</div>"


def card(building, facts, picture):
    name, title = building["name"], building["title"]
    asked = f"<p><b>You asked:</b> {html.escape(building['asked'])}</p>" if building.get("asked") else ""
    buttons = "".join(f'<button type="button" data-a="{key}" aria-pressed="false">{label}</button>' for key, label in ANSWERS)
    shown = html.escape(title)
    return (f'<section class="b" id="{name}" data-name="{shown}"><h2>{shown} <small>{facts["placed"]} in the level</small></h2>{asked}'
            + pair("card", name, title, picture, lambda which: f" <small>{facts[which]:,} triangles</small>")
            + f'<div class="why"><div><h3>Kept from the original</h3>{listed(building["kept"])}</div>'
            f'<div><h3>What’s new</h3>{listed(building["new"])}</div></div>'
            f"<details><summary>Compare every side</summary>{image(picture('sides', name, 'both'), f'{title} from every side: today above, new below')}</details>"
            f'<div class="ans" role="group" aria-label="Your answer for {shown}">{buttons}'
            f'<input type="text" aria-label="Note for {shown}" placeholder="What should change? (optional)"></div></section>')


def build(data, facts, picture, shown=()):
    title, number = data["title"], data["round"]
    buildings = data["buildings"]
    asked = [b for b in buildings if not b.get("approved")]
    heading = f"{title} review" + (f" {number}" if number > 1 else "")
    before, after = (sum(facts[b["name"]][which] * facts[b["name"]]["placed"] for b in buildings) for which, _ in WHICH)
    views = "".join(f'<div class="lv"><h3>{html.escape(v["title"])}</h3>{pair("view", v["name"], v["title"], picture)}</div>' for v in data["views"] if not shown or v["name"] in shown)
    return Template((HERE / "page.html").read_text(encoding="utf-8")).substitute(
        heading=html.escape(heading), intro=html.escape(data["intro"]), views=views,
        cost=f"These buildings go from {before:,} to {after:,} triangles in the whole level.",
        cards="".join(card(b, facts[b["name"]], picture) for b in asked),
        store=json.dumps(f"{title.lower().replace(' ', '-')}-{number}"), title=json.dumps(heading),
        words=json.dumps({"approve": "approve", "change": "change it", "keep": "keep today's"}))
