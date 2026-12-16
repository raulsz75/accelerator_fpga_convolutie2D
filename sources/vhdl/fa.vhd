library ieee;
use ieee.std_logic_1164.all;

entity FA is
  port (
    x : in  std_logic;   
    y : in  std_logic;   
    c : in  std_logic;   
    s : out std_logic    
  );
end FA;

architecture Behavioral of FA is
begin
  s <= x xor y xor c;
end Behavioral;
