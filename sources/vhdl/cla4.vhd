library ieee;
use ieee.std_logic_1164.all;

entity cla4 is
  port (
    x    : in  std_logic_vector(3 downto 0);
    y    : in  std_logic_vector(3 downto 0);
    cin  : in  std_logic;
    s    : out std_logic_vector(3 downto 0);
    cout : out std_logic
  );
end cla4;

architecture Structural of cla4 is
  signal c : std_logic_vector(4 downto 0);
begin
  c(0) <= cin;

  u_carry : entity work.CarryBlock
    port map (c0 => cin, x => x, y => y, c => c(4 downto 1));

  g_fa : for i in 0 to 3 generate
    u_fa : entity work.FA
      port map (x => x(i), y => y(i), c => c(i), s => s(i));
  end generate;

  cout <= c(4);
end Structural;
