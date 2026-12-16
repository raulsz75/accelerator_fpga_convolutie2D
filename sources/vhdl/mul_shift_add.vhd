library ieee;
use ieee.std_logic_1164.all;

entity mul_shift_add is
  port (
    clk  : in  std_logic;
    p    : in  std_logic_vector(7 downto 0);   
    m    : in  std_logic_vector(5 downto 0);    
    prod : out std_logic_vector(13 downto 0)    
  );
end mul_shift_add;

architecture rtl of mul_shift_add is
  type pp_t is array (0 to 5) of std_logic_vector(7 downto 0);
  signal pp : pp_t;

  signal a01, a23, a45 : std_logic_vector(11 downto 0);   
  signal b01, b23, b45 : std_logic_vector(11 downto 0);
  signal s01, s23, s45 : std_logic_vector(11 downto 0);
  signal r01, r23, r45 : std_logic_vector(11 downto 0);   

  signal c_a, c_b      : std_logic_vector(11 downto 0);   
  signal s_b           : std_logic_vector(11 downto 0);
  signal rb, r45b      : std_logic_vector(11 downto 0);  

  signal d_a, d_b      : std_logic_vector(15 downto 0);   
  signal s_c           : std_logic_vector(15 downto 0);
  signal rc            : std_logic_vector(13 downto 0);   
begin
  g_pp : for j in 0 to 5 generate
    pp(j) <= p when m(j) = '1' else (others => '0');
  end generate;

  a01 <= "0000" & pp(0);
  b01 <= "000" & pp(1) & '0';
  a23 <= "0000" & pp(2);
  b23 <= "000" & pp(3) & '0';
  a45 <= "0000" & pp(4);
  b45 <= "000" & pp(5) & '0';

  u_a01 : entity work.cla_add generic map (N => 12)
    port map (a => a01, b => b01, cin => '0', s => s01, cout => open);
  u_a23 : entity work.cla_add generic map (N => 12)
    port map (a => a23, b => b23, cin => '0', s => s23, cout => open);
  u_a45 : entity work.cla_add generic map (N => 12)
    port map (a => a45, b => b45, cin => '0', s => s45, cout => open);

  c_a <= r01;
  c_b <= r23(9 downto 0) & "00";
  u_b : entity work.cla_add generic map (N => 12)
    port map (a => c_a, b => c_b, cin => '0', s => s_b, cout => open);

  d_a <= "0000" & rb;
  d_b <= "00" & r45b(9 downto 0) & "0000";
  u_c : entity work.cla_add generic map (N => 16)
    port map (a => d_a, b => d_b, cin => '0', s => s_c, cout => open);

  process (clk)
  begin
    if rising_edge(clk) then
      r01  <= s01;
      r23  <= s23;
      r45  <= s45;
      rb   <= s_b;
      r45b <= r45;
      rc   <= s_c(13 downto 0);
    end if;
  end process;

  prod <= rc;
end rtl;
