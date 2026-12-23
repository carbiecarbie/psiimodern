import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
# Words that GLSL 3.30 keeps for itself. Some drivers accept them as names
# and others refuse the shader, so no test on one card can tell.
RESERVED = set("""
common partition active asm class union enum typedef template this packed goto
inline noinline volatile public static extern external interface long short
double half fixed unsigned superp input output hvec2 hvec3 hvec4 dvec2 dvec3
dvec4 fvec2 fvec3 fvec4 sampler3DRect filter image1D image2D image3D imageCube
iimage1D iimage2D iimage3D iimageCube uimage1D uimage2D uimage3D uimageCube
image1DArray image2DArray iimage1DArray iimage2DArray uimage1DArray
uimage2DArray image1DShadow image2DShadow image1DArrayShadow image2DArrayShadow
imageBuffer iimageBuffer uimageBuffer sizeof cast namespace using row_major
""".split())


def shaders(text):
    for m in re.finditer(r'R"\((.*?)\)"', text, re.S):
        code = re.sub(r'//[^\n]*|/\*.*?\*/', ' ', m[1], flags=re.S)
        yield text.count('\n', 0, m.start()) + 1, code


def reserved(text):
    return [(line, word) for line, code in shaders(text)
            for word in re.findall(r'[A-Za-z_]\w*', code) if word in RESERVED or '__' in word]


class ShaderTests(unittest.TestCase):
    def test_names(self):
        found = 0
        for path in sorted((ROOT / 'src/app').glob('*.cpp')):
            text = path.read_text(encoding='utf-8')
            found += len(re.findall('#version', text))
            self.assertEqual(reserved(text), [], path.name)
        self.assertGreater(found, 5)

    def test_control(self):
        self.assertEqual(reserved('int cast;\nR"(uniform float k,cast; // filter\n)"'), [(2, 'cast')])


if __name__ == '__main__':
    unittest.main()
