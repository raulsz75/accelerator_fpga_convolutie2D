library ieee;
use ieee.std_logic_1164.all;

package kernels_pkg is
  constant MAG_BITS : integer := 6;
  type mag_t is array (0 to 24) of integer range 0 to 63;
  type kernel_t is record
    mag  : mag_t;                          
    sgn  : std_logic_vector(24 downto 0);  
    neg  : integer range 0 to 25;         
    div  : integer range 1 to 256;         
    rnd  : integer range 0 to 128;         
    absf : std_logic;                      
  end record;
  type kernel_tab_t is array (0 to 15) of kernel_t;

  constant NUM_KERNELS : integer := 10;

  constant KERNELS : kernel_tab_t := (
    -- 0: identitate_3x3
    0 => (mag  => ( 0,  0,  0,  0,  0,
                    0,  0,  0,  0,  0,
                    0,  0,  1,  0,  0,
                    0,  0,  0,  0,  0,
                    0,  0,  0,  0,  0),
          sgn  => B"00000_00000_00000_00000_00000",
          neg  => 0, div => 1, rnd => 0, absf => '0'),
    -- 1: box_blur_3x3
    1 => (mag  => ( 0,  0,  0,  0,  0,
                    0,  1,  1,  1,  0,
                    0,  1,  1,  1,  0,
                    0,  1,  1,  1,  0,
                    0,  0,  0,  0,  0),
          sgn  => B"00000_00000_00000_00000_00000",
          neg  => 0, div => 9, rnd => 4, absf => '0'),
    -- 2: gaussian_3x3
    2 => (mag  => ( 0,  0,  0,  0,  0,
                    0,  1,  2,  1,  0,
                    0,  2,  4,  2,  0,
                    0,  1,  2,  1,  0,
                    0,  0,  0,  0,  0),
          sgn  => B"00000_00000_00000_00000_00000",
          neg  => 0, div => 16, rnd => 8, absf => '0'),
    -- 3: sharpen_3x3
    3 => (mag  => ( 0,  0,  0,  0,  0,
                    0,  0,  1,  0,  0,
                    0,  1,  5,  1,  0,
                    0,  0,  1,  0,  0,
                    0,  0,  0,  0,  0),
          sgn  => B"00000_00100_01010_00100_00000",
          neg  => 4, div => 1, rnd => 0, absf => '0'),
    -- 4: sobel_x_3x3
    4 => (mag  => ( 0,  0,  0,  0,  0,
                    0,  1,  0,  1,  0,
                    0,  2,  0,  2,  0,
                    0,  1,  0,  1,  0,
                    0,  0,  0,  0,  0),
          sgn  => B"00000_00010_00010_00010_00000",
          neg  => 3, div => 1, rnd => 0, absf => '1'),
    -- 5: sobel_y_3x3
    5 => (mag  => ( 0,  0,  0,  0,  0,
                    0,  1,  2,  1,  0,
                    0,  0,  0,  0,  0,
                    0,  1,  2,  1,  0,
                    0,  0,  0,  0,  0),
          sgn  => B"00000_00000_00000_01110_00000",
          neg  => 3, div => 1, rnd => 0, absf => '1'),
    -- 6: laplacian_3x3
    6 => (mag  => ( 0,  0,  0,  0,  0,
                    0,  0,  1,  0,  0,
                    0,  1,  4,  1,  0,
                    0,  0,  1,  0,  0,
                    0,  0,  0,  0,  0),
          sgn  => B"00000_00000_00100_00000_00000",
          neg  => 1, div => 1, rnd => 0, absf => '1'),
    -- 7: contur_3x3
    7 => (mag  => ( 0,  0,  0,  0,  0,
                    0,  1,  1,  1,  0,
                    0,  1,  8,  1,  0,
                    0,  1,  1,  1,  0,
                    0,  0,  0,  0,  0),
          sgn  => B"00000_01110_01010_01110_00000",
          neg  => 8, div => 1, rnd => 0, absf => '0'),
    -- 8: box_blur_5x5
    8 => (mag  => ( 1,  1,  1,  1,  1,
                    1,  1,  1,  1,  1,
                    1,  1,  1,  1,  1,
                    1,  1,  1,  1,  1,
                    1,  1,  1,  1,  1),
          sgn  => B"00000_00000_00000_00000_00000",
          neg  => 0, div => 25, rnd => 12, absf => '0'),
    -- 9: gaussian_5x5
    9 => (mag  => ( 1,  4,  6,  4,  1,
                    4, 16, 24, 16,  4,
                    6, 24, 36, 24,  6,
                    4, 16, 24, 16,  4,
                    1,  4,  6,  4,  1),
          sgn  => B"00000_00000_00000_00000_00000",
          neg  => 0, div => 256, rnd => 128, absf => '0'),
    -- others: identitate
    others => (mag  => ( 0,  0,  0,  0,  0,
                    0,  0,  0,  0,  0,
                    0,  0,  1,  0,  0,
                    0,  0,  0,  0,  0,
                    0,  0,  0,  0,  0),
          sgn  => B"00000_00000_00000_00000_00000",
          neg  => 0, div => 1, rnd => 0, absf => '0')
  );
end package kernels_pkg;
