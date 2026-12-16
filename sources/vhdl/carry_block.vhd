library ieee;
use ieee.std_logic_1164.all;

entity CarryBlock is
  port (
    c0 : in  std_logic;                     
    x  : in  std_logic_vector(3 downto 0);
    y  : in  std_logic_vector(3 downto 0);
    c  : out std_logic_vector(4 downto 1)   
  );
end CarryBlock;

architecture Behavioral of CarryBlock is
  signal g, p : std_logic_vector(3 downto 0);
begin
  g <= x and y;
  p <= x or y;

  c(1) <= g(0) or (p(0) and c0);
  c(2) <= g(1) or (p(1) and g(0)) or (p(1) and p(0) and c0);
  c(3) <= g(2) or (p(2) and g(1)) or (p(2) and p(1) and g(0)) or (p(2) and p(1) and p(0) and c0);
  c(4) <= g(3) or (p(3) and g(2)) or (p(3) and p(2) and g(1)) or (p(3) and p(2) and p(1) and g(0))
          or (p(3) and p(2) and p(1) and p(0) and c0);
end Behavioral;
