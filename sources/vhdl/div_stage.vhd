library ieee;
use ieee.std_logic_1164.all;

entity div_stage is
  port (
    r_in  : in  std_logic_vector(8 downto 0);   
    xbit  : in  std_logic;                      
    d     : in  std_logic_vector(8 downto 0);  
    r_out : out std_logic_vector(8 downto 0);
    q     : out std_logic                       
  );
end div_stage;

architecture rtl of div_stage is
  signal rs   : std_logic_vector(11 downto 0);
  signal nd   : std_logic_vector(11 downto 0);
  signal t    : std_logic_vector(11 downto 0);
begin
  rs <= "00" & r_in & xbit;           
  nd <= not ("000" & d);                  

  u_sub : entity work.cla_add generic map (N => 12)
    port map (a => rs, b => nd, cin => '1', s => t, cout => open);

  r_out <= rs(8 downto 0) when t(11) = '1' else t(8 downto 0);
  q     <= not t(11);
end rtl;
