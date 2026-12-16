library ieee;
use ieee.std_logic_1164.all;

entity cla_add is
  generic (
    N : integer := 16
  );
  port (
    a    : in  std_logic_vector(N-1 downto 0);
    b    : in  std_logic_vector(N-1 downto 0);
    cin  : in  std_logic;
    s    : out std_logic_vector(N-1 downto 0);
    cout : out std_logic
  );
end cla_add;

architecture Structural of cla_add is
  signal c : std_logic_vector(N/4 downto 0);
begin
  c(0) <= cin;

  g_blk : for k in 0 to N/4 - 1 generate
    u_cla4 : entity work.cla4
      port map (
        x    => a(4*k+3 downto 4*k),
        y    => b(4*k+3 downto 4*k),
        cin  => c(k),
        s    => s(4*k+3 downto 4*k),
        cout => c(k+1)
      );
  end generate;

  cout <= c(N/4);
end Structural;
