library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity bank_ram is
  generic (
    AW : integer := 12
  );
  port (
    clk   : in  std_logic;
    we    : in  std_logic;
    waddr : in  unsigned(AW-1 downto 0);
    wdata : in  std_logic_vector(31 downto 0);
    raddr : in  unsigned(AW-1 downto 0);
    rdata : out std_logic_vector(31 downto 0)
  );
end bank_ram;

architecture rtl of bank_ram is
  type ram_t is array (0 to 2**AW - 1) of std_logic_vector(31 downto 0);
  signal ram : ram_t;
  attribute ram_style : string;
  attribute ram_style of ram : signal is "block";
begin
  process (clk)
  begin
    if rising_edge(clk) then
      if we = '1' then
        ram(to_integer(waddr)) <= wdata;
      end if;
      rdata <= ram(to_integer(raddr));
    end if;
  end process;
end rtl;
