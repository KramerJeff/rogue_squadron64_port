import sys
import unittest
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import check
import edit
import shots
import takes

SHORT = '''
music: main theme
music start: 17.2

shot: hoth sky
  level: Hoth
  ship: Snowspeeder
  camera: circle, distance 2
  seconds: 4
  compare: wipe
  old: sky old, buildings old
  labels: OLD SKY | NEW SKY
  caption: NEW SKIES | Over every planet

shot: falcon
  level: Corellia
  ship: Millennium Falcon
  camera: fly past, turn 160 to 170
  seconds: 1.55
  caption: same

shot: end
  demo: 5
  seconds: 6
  card: ROGUE SQUADRON 64 | THE NATIVE PORT
  note: one
  note: two
'''


class ShotLists(unittest.TestCase):
    def test_a_list_is_read(self):
        t = shots.parse(SHORT)
        self.assertEqual([s.id for s in t.shots], ['hoth sky', 'falcon', 'end'])
        self.assertEqual(t.music_start, 17.2)
        a, b, c = t.shots
        self.assertEqual((a.level, a.craft, a.camera.distance, a.camera.turn), (18, 4, 0.84, (-5, 91)))
        self.assertEqual(a.old.settings, {'look_sky': 'n64', 'look_buildings': 'off'})
        self.assertEqual(a.caption, ('NEW SKIES', 'Over every planet'))
        self.assertTrue(b.caption_goes_on and b.camera.fixed)
        self.assertEqual(b.camera.turn, (160, 170))
        self.assertEqual((c.demo, c.notes), (5, ['one', 'two']))

    def test_order_of_lines_does_not_matter(self):
        t = shots.parse('shot: a\ncamera: circle\nseconds: 2\nship: Millennium Falcon\nlevel: Hoth\n')
        self.assertEqual(t.shots[0].camera.distance, 2.05)

    def test_another_craft_can_be_filmed(self):
        c = shots.parse('shot: a\nlevel: Chandrila\nseconds: 2\ncamera: circle around the TIE Bomber').shots[0].camera
        self.assertEqual((c.target, c.distance), ('tie_bomber', 0.72))

    def test_mistakes_name_the_line_and_the_choices(self):
        for text, words in (
            ('', 'no shots'),
            ('shot: a\nlevel: Hoht\nseconds: 2', 'line 2: there is no level "Hoht"; choose from: mos eisley'),
            ('shot: a\nlevel: Hoth', 'needs "seconds"'),
            ('shot: a\nseconds: 2', '"level" or "demo"'),
            ('shot: a\nlevel: Hoth\nseconds: 0', 'line 3: 0 is not between'),
            ('shot: a\nlevel: Hoth\nseconds: 2\nspeed: 3', 'line 4: a shot has no "speed"'),
            ('shot: a\nlevel: Hoth\nseconds: 2\nseconds: 3', 'line 4: "seconds" is there twice'),
            ('shot: a\nlevel: Hoth\nseconds: 2\ncompare: wipe', 'needs "old"'),
            ('shot: a\nlevel: Hoth\nseconds: 2\nold: skies old\ncompare: wipe', 'line 4: "skies old" is not'),
            ('shot: a\nlevel: Hoth\nseconds: 2\ncutscene: yes\ncamera: circle', 'is a cutscene'),
            ('shot: a\nlevel: Hoth\nseconds: 2\nshot: a', 'two shots called "a"'),
            ('shot: a\nlevel: Hoth\nseconds: 2\ncaption: same', 'no caption to go on with'),
            ('sound: 3\nshot: a', 'line 1: a trailer has no "sound"'),
            ('just words', 'line 1: write it as'),
        ):
            with self.subTest(text), self.assertRaises(shots.Mistake) as caught:
                shots.parse(text)
            self.assertIn(words, str(caught.exception))

    def test_frames_add_up_to_the_whole_length(self):
        t = shots.parse(''.join(f'shot: {i}\nlevel: Hoth\nseconds: 1.555\n' for i in range(9)))
        self.assertEqual(sum(shots.frame_counts(t.shots)), round(9 * 1.555 * 60))

    def test_every_list_in_the_folder_is_good(self):
        found = sorted((HERE / 'trailers').glob('*.txt'))
        self.assertGreaterEqual(len(found), 2)
        for path in found:
            with self.subTest(path.name):
                for shot in shots.parse(path.read_text()).shots:
                    self.assertTrue(not shot.flight or (HERE / 'flights' / f'{shot.flight}.txt').exists(), shot.flight)


class Takes(unittest.TestCase):
    def shot(self, text):
        return shots.parse('shot: a\nseconds: 2\n' + text).shots[0]

    def test_a_comparison_records_both_sides(self):
        s = self.shot('level: Hoth\ncompare: wipe\nold: n64\nskip: 3')
        t = takes.for_shot(s, 120)
        self.assertEqual(sorted(t), ['new', 'old', 'sound'])
        self.assertEqual((t['old'].size, t['new'].size), ((320, 240), (1920, 1080)))
        self.assertEqual(t['old'].film, t['new'].film)
        self.assertEqual(t['new'].film, ('start mission 91',))
        self.assertEqual(t['sound'].frames, 141)

    def test_side_by_side_has_no_sound(self):
        t = takes.for_shot(self.shot('level: Hoth\ncompare: side by side\nold: ships old'), 120)
        self.assertEqual(sorted(t), ['new', 'old'])
        self.assertEqual((t['old'].settings['look_ships'], t['new'].settings['look_ships']), ('off', 'on'))

    def test_captions_and_length_do_not_record_again_but_looks_do(self):
        a = takes.for_shot(self.shot('level: Hoth\ncaption: ONE'), 120)['new']
        b = takes.for_shot(self.shot('level: Hoth\ncaption: TWO'), 90)['new']
        c = takes.for_shot(self.shot('level: Hoth\nnew: sky old'), 120)['new']
        self.assertEqual(takes.key(a, 'g'), takes.key(b, 'g'))
        self.assertNotEqual(takes.key(a, 'g'), takes.key(c, 'g'))
        self.assertNotEqual(takes.key(a, 'g'), takes.key(a, 'h'))

    def test_a_moving_camera_records_again_when_the_length_changes(self):
        s = self.shot('level: Hoth\ncamera: circle')
        self.assertNotEqual(takes.key(takes.take(s, s.new, 120, ''), 'g'), takes.key(takes.take(s, s.new, 90, ''), 'g'))

    def test_only_steady_missions_film_every_frame(self):
        self.assertTrue(takes.for_shot(self.shot('level: Hoth'), 9)['new'].each)
        self.assertFalse(takes.for_shot(self.shot('demo: 1'), 9)['new'].each)
        self.assertFalse(takes.for_shot(self.shot('level: Hoth\ncutscene: yes'), 9)['new'].each)
        self.assertFalse(takes.for_shot(self.shot('level: Hoth\nnew: frame rate 30'), 9)['new'].each)

    def test_the_film_file_has_what_the_game_reads(self):
        t = takes.for_shot(self.shot('level: Hoth\nbottom screen: yes\ncamera: follow'), 120)['new']
        text = takes.film_file(t, 'V', 'B', 6)
        self.assertEqual(text, 'video V\nlog take.log\nframes 120\nfast 16\nslow 6\nstart mission 1\n'
                               'camera player 0.638 215 147 -10 -5 120 0\nquiet\nbottom B\neach\n')

    def test_the_naboo_ship_brings_its_cheats(self):
        self.assertIn('HALIFAX?', takes.for_shot(self.shot('level: Hoth\nship: Naboo Starfighter'), 9)['new'].args)

    def test_dropped_frames_are_noticed(self):
        good = [(i, i // 2, i + 7, 0) for i in range(60)]
        self.assertTrue(takes.steady(good, True))
        self.assertFalse(takes.steady(good[:20] + good[30:], True))
        self.assertFalse(takes.steady([], True))
        ahead = [(i, 0, s + (3 if s in (30, 31) else 0), 0) for i, _, s, _ in good]
        self.assertTrue(takes.steady(ahead, True))
        self.assertFalse(takes.steady(good[:40] + [(i, f, s + 1, a) for i, f, s, a in good[40:]], True))
        self.assertTrue(takes.steady([(i * 2, 0, 0, 0) for i in range(30)], False))
        self.assertFalse(takes.steady([(0, 0, 0, 0), (30, 0, 0, 0)], False))


class Edits(unittest.TestCase):
    def build(self, text, art=(), **more):
        shot = shots.parse('shot: a\nlevel: Hoth\nseconds: 2\n' + text).shots[0]
        art = {name: f'{name}.png' for name in ('line', 'shade', *art)}
        given = {'takes': {'new': 'n.mp4', 'old': 'o.mp4', 'bottom': 'b.mp4'}, 'goes_on': False, 'first': False, **more}
        return edit.segment(shot, 120, art=art, encoder=['-c:v', 'x'], out='out.mp4', **given)

    def graph(self, command):
        return command[command.index('-filter_complex') + 1]

    def test_every_kind_makes_a_whole_graph(self):
        for text, art in (('', ()), ('caption: A | B', ['caption']), ('bottom screen: yes', ['device', 'beside']),
                          ('compare: wipe\nold: n64', ['label_old', 'label_new']),
                          ('compare: reveal\nold: n64', ['before', 'title']),
                          ('compare: side by side\nold: ships old', ['sides']), ('card: A | B', ['card'])):
            with self.subTest(text):
                command = self.build(text, art)
                graph = self.graph(command)
                last = command[command.index('-map') + 1].strip('[]')
                made = [s.rsplit('[', 1)[1].strip(']') for s in graph.split(';')]
                self.assertIn(last, made)
                for name in art:
                    self.assertIn(f'{name}.png', command)
                for i in range(command.count('-i')):
                    self.assertEqual(graph.count(f'[{i}:v]'), 1)
                self.assertEqual(command[command.index('-frames:v') + 1], '120')

    def test_a_caption_that_goes_on_does_not_blink(self):
        fades = self.graph(self.build('caption: A', ['caption'], goes_on=True))
        self.assertIn('fade=in', fades)
        self.assertNotIn('fade=out', fades)

    def test_a_wipe_ends_inside_the_shot(self):
        for seconds in (1.0, 1.5, 2.0, 4.5, 9.0):
            start, move, hold = edit.wipe_times(seconds)
            self.assertLess(start + move, hold)
            self.assertLess(hold + move, seconds)


class Checks(unittest.TestCase):
    SOUND = '    I:         -15.2 LUFS\n    Peak:       -2.1 dBFS\n'

    def found(self, log, length=8.0, sound=SOUND):
        listed = shots.parse('shot: a\nlevel: Hoth\nseconds: 4\nshot: b\nlevel: Hoth\nseconds: 2\n'
                             'shot: c\nlevel: Hoth\nseconds: 2\ncard: A').shots
        return check.problems(log + sound, listed, [240, 120, 120], 60, length)

    def test_a_good_trailer_passes(self):
        self.assertEqual(self.found('black_start:0 black_end:0.3'), [])
        self.assertEqual(self.found('black_start:7.5 black_end:8'), [])

    def test_faults_name_the_shot(self):
        self.assertEqual(self.found('black_start:4.5 black_end:5.5'), ['"b" is black from 4.5 s to 5.5 s'])
        self.assertEqual(self.found('lavfi.freezedetect.freeze_start: 1.5\n'), ['"a" is frozen from 1.5 s to 8.0 s'])

    def test_the_loudness_is_set_from_what_was_measured(self):
        self.assertEqual(check.level('I: -20.5 LUFS'), 'volume=5.50dB,alimiter=limit=0.79:level=false')
        self.assertEqual(check.level('I: -70.0 LUFS'), 'anull')
        self.assertEqual(check.level('I: -inf LUFS'), 'anull')

    def test_length_and_sound_are_checked(self):
        self.assertIn('not 8.00 s', self.found('', 7.0)[0])
        self.assertEqual(self.found('', sound=''), ['there is no sound'])
        self.assertIn('loudness', self.found('', sound='I: -25.0 LUFS\nPeak: -9.0 dBFS')[0])
        self.assertIn('peaks', self.found('', sound='I: -15.0 LUFS\nPeak: 0.4 dBFS')[0])


if __name__ == '__main__':
    unittest.main()
