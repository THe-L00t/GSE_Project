# The opening's pacing: film frame (what is rendered and played, 24 fps) -> story frame (what the shots, poses and
# spores were written against, 1..360). Each shot is held longer on its own; cuts land on whole film frames.
FPS = 24
STORY_LAST = 360

# (film frame, story frame) at each cut, and the last frame.
KNOTS = [(1, 1), (121, 73), (241, 145), (321, 191), (381, 217), (477, 263), (537, 289), (668, 360)]
FILM_LAST = KNOTS[-1][0]


def story(film):
	for (fa, sa), (fb, sb) in zip(KNOTS, KNOTS[1:]):
		if film <= fb:
			return sa + (film - fa) * (sb - sa) / (fb - fa)
	return float(STORY_LAST)


def film(story_frame):
	for (fa, sa), (fb, sb) in zip(KNOTS, KNOTS[1:]):
		if story_frame <= sb:
			return fa + (story_frame - sa) * (fb - fa) / (sb - sa)
	return float(FILM_LAST)
