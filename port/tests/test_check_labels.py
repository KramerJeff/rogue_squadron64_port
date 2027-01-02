import unittest

from check_labels import problems


def listing(**tests):
    return {"tests": [
        {"name": name, "properties": [{"name": "TIMEOUT", "value": 5}] + (
            [] if labels is None else [{"name": "LABELS", "value": labels}])}
        for name, labels in tests.items()]}


class CheckLabels(unittest.TestCase):
    def test_one_tier_label_passes(self):
        self.assertEqual(problems(listing(a=["unit"], b=["slow"], c=["boot"], d=["menus", "extra"])), [])

    def test_no_label_fails(self):
        self.assertEqual(problems(listing(a=["unit"], b=None, c=["extra"])), ["b ()", "c ()"])

    def test_two_tier_labels_fail(self):
        self.assertEqual(problems(listing(a=["unit", "boot"])), ["a (unit boot)"])

    def test_a_test_without_properties_fails(self):
        self.assertEqual(problems({"tests": [{"name": "a"}]}), ["a ()"])

    def test_an_empty_listing_fails(self):
        self.assertEqual(problems({"tests": []}), ["no tests listed"])


if __name__ == "__main__":
    unittest.main()
